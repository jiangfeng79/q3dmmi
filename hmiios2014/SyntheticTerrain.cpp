#include "SyntheticTerrain.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace
{
bool finite(const QVector3D& value)
{
    return std::isfinite(value.x()) && std::isfinite(value.y()) && std::isfinite(value.z());
}

#ifndef HMIIOS_DISABLE_RANDOM_TERRAIN
double gridSeed(int x, int y, std::uint32_t seed)
{
    std::uint32_t value =
        seed ^ (static_cast<std::uint32_t>(x) * 0x9e3779b9u) ^ (static_cast<std::uint32_t>(y) * 0x85ebca6bu);
    value = (value ^ (value >> 16)) * 0x7feb352du;
    value = (value ^ (value >> 15)) * 0x846ca68bu;
    value ^= value >> 16;
    return static_cast<double>(value) / std::numeric_limits<std::uint32_t>::max();
}

double smoothNoise(double x, double y, std::uint32_t seed)
{
    const int cellX = static_cast<int>(std::floor(x));
    const int cellY = static_cast<int>(std::floor(y));
    const auto fade = [](double t) { return t * t * t * (t * (t * 6.0 - 15.0) + 10.0); };
    const double u = fade(x - cellX);
    const double v = fade(y - cellY);
    const double lower = std::lerp(gridSeed(cellX, cellY, seed), gridSeed(cellX + 1, cellY, seed), u);
    const double upper = std::lerp(gridSeed(cellX, cellY + 1, seed), gridSeed(cellX + 1, cellY + 1, seed), u);
    return std::lerp(lower, upper, v);
}
#endif
}  // namespace

TerrainMesh::TerrainMesh(std::vector<TerrainVertex> vertices, std::vector<std::uint32_t> indices,
                         std::vector<QVector2D> textureCoordinates)
    : m_vertices(std::move(vertices)),
      m_indices(std::move(indices)),
      m_textureCoordinates(std::move(textureCoordinates))
{
    if (m_vertices.empty() || m_vertices.size() > std::numeric_limits<std::uint32_t>::max() || m_indices.empty()
        || m_indices.size() % 3 != 0 || m_indices.size() > static_cast<size_t>(std::numeric_limits<int>::max()))
        throw std::invalid_argument("Terrain mesh requires vertices and complete indexed triangles");
    if (!m_textureCoordinates.empty() && m_textureCoordinates.size() != m_vertices.size())
        throw std::invalid_argument("Terrain texture coordinates must match the vertex count");

    for (const TerrainVertex& vertex : m_vertices)
    {
        if (!finite(vertex.position) || !finite(vertex.normal)
            || std::abs(vertex.normal.lengthSquared() - 1.0f) > 0.001f)
            throw std::invalid_argument("Terrain positions must be finite and normals must be finite unit vectors");
    }
    for (const QVector2D& coordinates : m_textureCoordinates)
        if (!std::isfinite(coordinates.x()) || !std::isfinite(coordinates.y()))
            throw std::invalid_argument("Terrain texture coordinates must be finite");
    for (std::uint32_t index : m_indices)
        if (index >= m_vertices.size())
            throw std::out_of_range("Terrain triangle index is outside the vertex buffer");
    m_boundsMinimum = m_boundsMaximum = m_vertices[m_indices.front()].position;
    for (std::uint32_t index : m_indices)
    {
        const QVector3D& position = m_vertices[index].position;
        m_boundsMinimum.setX(std::min(m_boundsMinimum.x(), position.x()));
        m_boundsMinimum.setY(std::min(m_boundsMinimum.y(), position.y()));
        m_boundsMinimum.setZ(std::min(m_boundsMinimum.z(), position.z()));
        m_boundsMaximum.setX(std::max(m_boundsMaximum.x(), position.x()));
        m_boundsMaximum.setY(std::max(m_boundsMaximum.y(), position.y()));
        m_boundsMaximum.setZ(std::max(m_boundsMaximum.z(), position.z()));
    }
    const double floatLimit = std::numeric_limits<float>::max();
    if (static_cast<double>(m_boundsMaximum.x()) - m_boundsMinimum.x() > floatLimit
        || static_cast<double>(m_boundsMaximum.y()) - m_boundsMinimum.y() > floatLimit
        || static_cast<double>(m_boundsMaximum.z()) - m_boundsMinimum.z() > floatLimit)
        throw std::invalid_argument("Terrain mesh bounds exceed float-representable extents");
    for (size_t i = 0; i < m_indices.size(); i += 3)
    {
        const QVector3D& a = m_vertices[m_indices[i]].position;
        const QVector3D& b = m_vertices[m_indices[i + 1]].position;
        const QVector3D& c = m_vertices[m_indices[i + 2]].position;
        const double abX = static_cast<double>(b.x()) - a.x();
        const double abY = static_cast<double>(b.y()) - a.y();
        const double abZ = static_cast<double>(b.z()) - a.z();
        const double acX = static_cast<double>(c.x()) - a.x();
        const double acY = static_cast<double>(c.y()) - a.y();
        const double acZ = static_cast<double>(c.z()) - a.z();
        if (abY * acZ - abZ * acY == 0 && abZ * acX - abX * acZ == 0 && abX * acY - abY * acX == 0)
            throw std::invalid_argument("Terrain triangles must have nonzero area");
    }
}

std::optional<TerrainRayHit> TerrainMesh::intersectRay(const QVector3D& origin, const QVector3D& direction,
                                                       double maximumDistance, bool doubleSided) const
{
    const double length = std::hypot(double(direction.x()), double(direction.y()), double(direction.z()));
    if (!finite(origin) || !finite(direction) || length == 0 || !std::isfinite(maximumDistance) || maximumDistance <= 0)
        throw std::invalid_argument("Terrain picking requires a finite ray, nonzero direction and positive distance");
    using Vector = std::array<double, 3>;
    const Vector ray{direction.x() / length, direction.y() / length, direction.z() / length};
    const auto dot = [](const Vector& a, const Vector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    const auto cross = [](const Vector& a, const Vector& b) -> Vector {
        return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    };
    double enter = 0, exit = maximumDistance;
    for (int axis = 0; axis < 3; ++axis)
    {
        if (ray[axis] == 0)
        {
            if (origin[axis] < m_boundsMinimum[axis] || origin[axis] > m_boundsMaximum[axis])
                return {};
            continue;
        }
        double first = (double(m_boundsMinimum[axis]) - origin[axis]) / ray[axis];
        double last = (double(m_boundsMaximum[axis]) - origin[axis]) / ray[axis];
        if (first > last)
            std::swap(first, last);
        enter = std::max(enter, first);
        exit = std::min(exit, last);
        if (enter > exit)
            return {};
    }
    std::optional<TerrainRayHit> result;
    double nearest = maximumDistance;
    for (size_t i = 0; i < m_indices.size(); i += 3)
    {
        const auto& a = m_vertices[m_indices[i]].position;
        const auto& b = m_vertices[m_indices[i + 1]].position;
        const auto& c = m_vertices[m_indices[i + 2]].position;
        const Vector ab{double(b.x()) - a.x(), double(b.y()) - a.y(), double(b.z()) - a.z()};
        const Vector ac{double(c.x()) - a.x(), double(c.y()) - a.y(), double(c.z()) - a.z()};
        const Vector p = cross(ray, ac);
        const double determinant = dot(ab, p);
        const double threshold = 1e-12 * std::sqrt(dot(ab, ab) * dot(ac, ac));
        if (doubleSided ? std::abs(determinant) <= threshold : determinant <= threshold)
            continue;
        const Vector offset{double(origin.x()) - a.x(), double(origin.y()) - a.y(), double(origin.z()) - a.z()};
        const double u = dot(offset, p) / determinant;
        if (u < -1e-8 || u > 1 + 1e-8)
            continue;
        const Vector q = cross(offset, ab);
        const double v = dot(ray, q) / determinant;
        if (v < -1e-8 || u + v > 1 + 1e-8)
            continue;
        const double distance = dot(ac, q) / determinant;
        if (distance < 0 || distance > nearest)
            continue;
        nearest = distance;
        result = TerrainRayHit{QVector3D(double(origin.x()) + ray[0] * distance, double(origin.y()) + ray[1] * distance,
                                         double(origin.z()) + ray[2] * distance),
                               distance, static_cast<std::uint32_t>(i / 3)};
    }
    return result;
}

SyntheticTerrain::SyntheticTerrain(TerrainParameters parameters) : m_parameters(std::move(parameters))
{
    const QRectF& bounds = m_parameters.mapBounds;
    const double floatLimit = std::numeric_limits<float>::max();
    if (!std::isfinite(bounds.left()) || !std::isfinite(bounds.right()) || !std::isfinite(bounds.top())
        || !std::isfinite(bounds.bottom()) || !std::isfinite(bounds.width()) || !std::isfinite(bounds.height())
        || bounds.width() <= 0 || bounds.height() <= 0 || bounds.width() > floatLimit || bounds.height() > floatLimit
        || std::abs(bounds.left()) > floatLimit || std::abs(bounds.right()) > floatLimit
        || std::abs(bounds.top()) > floatLimit || std::abs(bounds.bottom()) > floatLimit
        || static_cast<float>(bounds.left()) >= static_cast<float>(bounds.right())
        || static_cast<float>(bounds.top()) >= static_cast<float>(bounds.bottom()))
        throw std::invalid_argument("Terrain bounds must have finite, positive, float-representable extents");
    if (m_parameters.columns < 2 || m_parameters.rows < 2)
        throw std::invalid_argument("Terrain grid dimensions must be at least two");
    const std::uint64_t vertexCount = static_cast<std::uint64_t>(m_parameters.columns) * m_parameters.rows;
    if (vertexCount > std::numeric_limits<std::uint32_t>::max()
        || 6ULL * (m_parameters.columns - 1) * (m_parameters.rows - 1) > std::numeric_limits<int>::max())
        throw std::invalid_argument("Terrain grid dimensions exceed indexed mesh limits");
    const auto minimumSpacing = [](double first, double last) {
        const float extent = static_cast<float>(std::max(std::abs(first), std::abs(last)));
        const float next = std::nextafter(extent, std::numeric_limits<float>::infinity());
        return std::isfinite(next) ? static_cast<double>(next) - extent
                                   : static_cast<double>(extent) - std::nextafter(extent, 0.0f);
    };
    // Midpoint ties can collapse two samples even when spacing equals one float step.
    if (bounds.width() / (m_parameters.columns - 1) <= minimumSpacing(bounds.left(), bounds.right())
        || bounds.height() / (m_parameters.rows - 1) <= minimumSpacing(bounds.top(), bounds.bottom()))
        throw std::invalid_argument("Terrain grid spacing is too small for float world coordinates");
    if (!std::isfinite(m_parameters.maximumElevationMetres) || m_parameters.maximumElevationMetres < 0
        || !std::isfinite(m_parameters.verticalExaggeration) || m_parameters.verticalExaggeration <= 0
        || static_cast<double>(m_parameters.maximumElevationMetres) * m_parameters.verticalExaggeration > floatLimit)
        throw std::invalid_argument("Terrain elevation and exaggeration must produce finite, nonnegative heights");
}

float SyntheticTerrain::elevationAt(double mapX, double mapY) const
{
    if (!std::isfinite(mapX) || !std::isfinite(mapY))
        throw std::invalid_argument("Terrain sample coordinates must be finite");
    const QRectF& bounds = m_parameters.mapBounds;
    if (mapX < bounds.left() || mapX > bounds.right() || mapY < bounds.top() || mapY > bounds.bottom())
        throw std::out_of_range("Terrain sample is outside the map bounds");
#ifdef HMIIOS_DISABLE_RANDOM_TERRAIN
    return 0.0f;
#else
    const double x = (mapX - bounds.left()) / bounds.width();
    const double y = (mapY - bounds.top()) / bounds.height();
    const std::uint32_t seed = m_parameters.seed;
    const double noise = 0.6 * smoothNoise(x * 3.0, y * 3.0, seed)
                         + 0.25 * smoothNoise(x * 7.0, y * 7.0, seed ^ 0x9e3779b9u)
                         + 0.15 * smoothNoise(x * 15.0, y * 15.0, seed ^ 0x85ebca6bu);
    const auto hill = [=](int site, double centerX, double centerY, double radius) {
        const double dx = (x - centerX - (gridSeed(site, 0, seed) - 0.5) * 0.16) / radius;
        const double dy = (y - centerY - (gridSeed(site, 1, seed) - 0.5) * 0.16) / radius;
        return std::exp(-(dx * dx + dy * dy));
    };
    const double hills = 1.0
                         - (1.0 - hill(1, 0.25, 0.35, 0.18)) * (1.0 - 0.9 * hill(2, 0.65, 0.60, 0.22))
                               * (1.0 - 0.75 * hill(3, 0.45, 0.80, 0.15));
    return static_cast<float>(m_parameters.maximumElevationMetres * std::clamp(0.15 * noise + 0.85 * hills, 0.0, 1.0));
#endif
}

QVector3D SyntheticTerrain::worldPositionAt(double mapX, double mapY) const
{
    const float elevation = elevationAt(mapX, mapY);
    return QVector3D(static_cast<float>(mapX), elevation * m_parameters.verticalExaggeration,
                     static_cast<float>(-mapY));
}

QVector3D SyntheticTerrain::gridWorldPosition(int column, int row) const
{
    if (column < 0 || column >= m_parameters.columns || row < 0 || row >= m_parameters.rows)
        throw std::out_of_range("Terrain grid sample is outside the grid dimensions");
    const QRectF& bounds = m_parameters.mapBounds;
    const double x = column == m_parameters.columns - 1
                         ? bounds.right()
                         : bounds.left() + bounds.width() * (static_cast<double>(column) / (m_parameters.columns - 1));
    const double y = row == m_parameters.rows - 1
                         ? bounds.bottom()
                         : bounds.top() + bounds.height() * (static_cast<double>(row) / (m_parameters.rows - 1));
    return worldPositionAt(x, y);
}

QPointF SyntheticTerrain::mapPosition(const QVector3D& worldPosition)
{
    if (!finite(worldPosition))
        throw std::invalid_argument("Terrain world coordinates must be finite");
    return QPointF(worldPosition.x(), -worldPosition.z());
}

TerrainMesh SyntheticTerrain::generateMesh() const
{
    const int columns = m_parameters.columns;
    const int rows = m_parameters.rows;
    const auto offset = [columns](int column, int row) { return static_cast<size_t>(row) * columns + column; };
    std::vector<TerrainVertex> vertices(static_cast<size_t>(columns) * rows);
    std::vector<QVector2D> uv(vertices.size());
    for (int row = 0; row < rows; ++row)
        for (int column = 0; column < columns; ++column)
        {
            const size_t index = offset(column, row);
            vertices[index].position = gridWorldPosition(column, row);
            uv[index] = QVector2D(static_cast<float>(column) / (columns - 1), static_cast<float>(row) / (rows - 1));
        }
    for (int row = 0; row < rows; ++row)
        for (int column = 0; column < columns; ++column)
        {
            const QVector3D& left = vertices[offset(std::max(0, column - 1), row)].position;
            const QVector3D& right = vertices[offset(std::min(columns - 1, column + 1), row)].position;
            const QVector3D& south = vertices[offset(column, std::max(0, row - 1))].position;
            const QVector3D& north = vertices[offset(column, std::min(rows - 1, row + 1))].position;
            const double dx = static_cast<double>(right.x()) - left.x();
            const double dyX = static_cast<double>(right.y()) - left.y();
            const double dz = static_cast<double>(north.z()) - south.z();
            const double dyZ = static_cast<double>(north.y()) - south.y();
            const double nx = dyX * dz;
            const double ny = -dx * dz;
            const double nz = dx * dyZ;
            const double length = std::hypot(nx, ny, nz);
            if (!std::isfinite(length) || length == 0)
                throw std::invalid_argument("Terrain grid cannot produce finite nonzero normals");
            vertices[offset(column, row)].normal = QVector3D(nx / length, ny / length, nz / length);
        }
    std::vector<std::uint32_t> indices;
    indices.reserve(6ULL * (columns - 1) * (rows - 1));
    for (int row = 0; row < rows - 1; ++row)
        for (int column = 0; column < columns - 1; ++column)
        {
            const auto a = static_cast<std::uint32_t>(offset(column, row));
            const auto b = a + 1;
            const auto c = a + static_cast<std::uint32_t>(columns);
            const auto d = c + 1;
            indices.insert(indices.end(), {a, b, c, b, d, c});
        }
    return TerrainMesh(std::move(vertices), std::move(indices), std::move(uv));
}
