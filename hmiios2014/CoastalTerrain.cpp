#include "CoastalTerrain.h"

#include <QDebug>
#include <QPolygonF>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <unordered_map>

#include "polygonTessellator.h"

namespace
{
QPainterPath contourPath(const std::shared_ptr<const LayerGeometry>& geometry)
{
    if (!geometry || geometry->rings.empty())
        throw std::invalid_argument("Map polygons are still loading; return to 2D and retry the 3D preview");
    if (geometry->renderType.size() + 1 != geometry->rings.size())
        throw std::invalid_argument("Terrain contour ring metadata is inconsistent");
    if (geometry->rings.front() != 0)
        throw std::invalid_argument("Terrain contour rings must start at the first vertex");
    QPainterPath path;
    path.setFillRule(Qt::OddEvenFill);
    for (size_t i = 0; i + 1 < geometry->rings.size(); ++i)
    {
        const int start = geometry->rings[i];
        const int end = geometry->rings[i + 1];
        if (start < 0 || end < start || static_cast<size_t>(end) > geometry->vertices.size()
            || (end > start && end - start < 3))
            throw std::invalid_argument("Terrain contour has an invalid ring range");
        if (start == end)
            continue;
        QPolygonF polygon;
        for (int j = start; j < end; ++j)
        {
            const auto& vertex = geometry->vertices[j];
            if (!std::isfinite(vertex.x) || !std::isfinite(vertex.y))
                throw std::invalid_argument("Terrain contour coordinates must be finite");
            polygon.append(QPointF(vertex.x, vertex.y));
        }
        path.addPolygon(polygon);
        path.closeSubpath();
    }
    return path.simplified();
}

std::vector<Vertex> tessellate(const QPainterPath& path)
{
    std::vector<Vertex> vertices;
    std::vector<PolygonRingRange> rings;
    for (const auto& polygon : path.toSubpathPolygons())
    {
        const int start = static_cast<int>(vertices.size());
        for (const auto& point : polygon)
            vertices.push_back({static_cast<float>(point.x()), static_cast<float>(point.y()), 0});
        if (vertices.size() - start >= 3)
            rings.push_back({start, static_cast<int>(vertices.size())});
    }
    return triangulatePolygonRings(vertices, rings);
}

double squaredDistance(const QPointF& point, const QPointF& a, const QPointF& b)
{
    const QPointF edge = b - a;
    const double length = QPointF::dotProduct(edge, edge);
    const double t = length == 0 ? 0 : std::clamp(QPointF::dotProduct(point - a, edge) / length, 0.0, 1.0);
    const QPointF offset = point - (a + edge * t);
    return QPointF::dotProduct(offset, offset);
}

class MeshBuilder
{
public:
    explicit MeshBuilder(const CoastalTerrain& terrain, bool flat = false, float elevation = 0, float offset = 0,
                         bool stitchFlat = false)
        : m_terrain(terrain), m_flat(flat), m_elevation(elevation), m_offset(offset), m_stitchFlat(stitchFlat)
    {
    }

    void triangle(Vertex a, Vertex b, Vertex c, bool addInterior)
    {
        const double area = (static_cast<double>(b.x) - a.x) * (static_cast<double>(c.y) - a.y)
                            - (static_cast<double>(b.y) - a.y) * (static_cast<double>(c.x) - a.x);
        if (area == 0)
            return;  // Boolean clipping can leave zero-area boundary fragments.
        if (area < 0)
            std::swap(b, c);
        if (addInterior)
        {
            const Vertex center{float((double(a.x) + b.x + c.x) / 3), float((double(a.y) + b.y + c.y) / 3), 0};
            triangle(a, b, center, false);
            triangle(b, c, center, false);
            triangle(c, a, center, false);
            return;
        }
        for (const Vertex vertex : {a, b, c})
            m_indices.push_back(index(vertex));
    }

    std::shared_ptr<const TerrainMesh> mesh() const
    {
        if (m_indices.empty())
            return {};
        if (m_flat && !m_stitchFlat)
            return std::make_shared<const TerrainMesh>(m_vertices, m_indices, m_uv);

        std::map<std::pair<int, float>, std::vector<std::uint32_t>> lines;
        for (size_t i = 0; i < m_indices.size(); i += 3)
            for (size_t j = 0; j < 3; ++j)
            {
                const auto a = m_indices[i + j];
                const auto b = m_indices[i + (j + 1) % 3];
                for (int axis : {0, 2})
                    if (m_vertices[a].position[axis] == m_vertices[b].position[axis])
                    {
                        auto& line = lines[{axis, m_vertices[a].position[axis]}];
                        line.push_back(a);
                        line.push_back(b);
                    }
            }
        for (auto& [key, line] : lines)
        {
            const int along = 2 - key.first;
            std::sort(line.begin(), line.end(), [&](std::uint32_t a, std::uint32_t b) {
                return m_vertices[a].position[along] < m_vertices[b].position[along];
            });
            line.erase(std::unique(line.begin(), line.end()), line.end());
        }

        // Clipping can subdivide one side of a grid edge but not the other. Stitch
        // both sides before lifting the mesh, so nonlinear heights cannot open cracks.
        std::vector<std::uint32_t> indices;
        indices.reserve(m_indices.size());
        std::vector<std::array<std::uint32_t, 3>> pending;
        for (size_t i = 0; i < m_indices.size(); i += 3)
        {
            pending.push_back({m_indices[i], m_indices[i + 1], m_indices[i + 2]});
            while (!pending.empty())
            {
                const auto triangle = pending.back();
                pending.pop_back();
                bool split = false;
                for (size_t j = 0; j < 3 && !split; ++j)
                {
                    const auto a = triangle[j], b = triangle[(j + 1) % 3], c = triangle[(j + 2) % 3];
                    for (int axis : {0, 2})
                    {
                        if (m_vertices[a].position[axis] != m_vertices[b].position[axis])
                            continue;
                        const auto found = lines.find({axis, m_vertices[a].position[axis]});
                        if (found == lines.end())
                            continue;
                        const auto& line = found->second;
                        const int along = 2 - axis;
                        const float first = std::min(m_vertices[a].position[along], m_vertices[b].position[along]);
                        const float last = std::max(m_vertices[a].position[along], m_vertices[b].position[along]);
                        const auto begin = std::upper_bound(line.begin(), line.end(), first,
                                                            [&](float coordinate, std::uint32_t vertex) {
                                                                return coordinate < m_vertices[vertex].position[along];
                                                            });
                        const auto end =
                            std::lower_bound(begin, line.end(), last, [&](std::uint32_t vertex, float coordinate) {
                                return m_vertices[vertex].position[along] < coordinate;
                            });
                        if (begin == end)
                            continue;
                        const auto midpoint = *(begin + (end - begin) / 2);
                        pending.push_back({a, midpoint, c});
                        pending.push_back({midpoint, b, c});
                        split = true;
                        break;
                    }
                }
                if (!split)
                    indices.insert(indices.end(), triangle.begin(), triangle.end());
            }
        }
        return std::make_shared<const TerrainMesh>(m_vertices, std::move(indices), m_uv);
    }

    std::shared_ptr<const TerrainMesh> takeBatch()
    {
        if (m_batchStart == m_indices.size())
            return {};
        std::vector<TerrainVertex> vertices;
        std::vector<QVector2D> uv;
        std::vector<std::uint32_t> indices;
        std::unordered_map<std::uint32_t, std::uint32_t> lookup;
        indices.reserve(m_indices.size() - m_batchStart);
        for (size_t i = m_batchStart; i < m_indices.size(); ++i)
        {
            const auto source = m_indices[i];
            const auto [found, inserted] = lookup.emplace(source, static_cast<std::uint32_t>(vertices.size()));
            if (inserted)
            {
                vertices.push_back(m_vertices[source]);
                uv.push_back(m_uv[source]);
            }
            indices.push_back(found->second);
        }
        m_batchStart = m_indices.size();
        return std::make_shared<const TerrainMesh>(std::move(vertices), std::move(indices), std::move(uv));
    }

private:
    std::uint32_t index(const Vertex& vertex)
    {
        const auto key = std::make_pair(vertex.x, vertex.y);
        const auto found = m_lookup.find(key);
        if (found != m_lookup.end())
            return found->second;
        const auto& parameters = m_terrain.parameters();
        const auto& bounds = parameters.mapBounds;
        const double x = std::clamp(static_cast<double>(vertex.x), bounds.left(), bounds.right());
        const double y = std::clamp(static_cast<double>(vertex.y), bounds.top(), bounds.bottom());
        const float elevation = m_flat ? m_elevation : m_terrain.landElevationAt(x, y);
        QVector3D normal(0, 1, 0);
        if (!m_flat)
        {
            // Resolve slopes at mesh spacing, not metre-scale features absent from the clipped triangles.
            const double spacingX = bounds.width() / (parameters.columns - 1);
            const double spacingY = bounds.height() / (parameters.rows - 1);
            const double left = std::max(bounds.left(), x - spacingX);
            const double right = std::min(bounds.right(), x + spacingX);
            const double south = std::max(bounds.top(), y - spacingY);
            const double north = std::min(bounds.bottom(), y + spacingY);
            const double dx = (m_terrain.landElevationAt(right, y) - m_terrain.landElevationAt(left, y))
                              * parameters.verticalExaggeration / (right - left);
            const double dy = (m_terrain.landElevationAt(x, north) - m_terrain.landElevationAt(x, south))
                              * parameters.verticalExaggeration / (north - south);
            const double length = std::hypot(dx, 1.0, dy);
            normal = QVector3D(-dx / length, 1 / length, dy / length);
        }
        if (m_vertices.size() >= std::numeric_limits<std::uint32_t>::max())
            throw std::length_error("Clipped terrain exceeds 32-bit vertex indices");
        const auto result = static_cast<std::uint32_t>(m_vertices.size());
        m_lookup.emplace(key, result);
        m_vertices.push_back(
            {QVector3D(vertex.x, elevation * parameters.verticalExaggeration + m_offset, -vertex.y), normal});
        m_uv.emplace_back((x - bounds.left()) / bounds.width(), (y - bounds.top()) / bounds.height());
        return result;
    }

    const CoastalTerrain& m_terrain;
    bool m_flat;
    float m_elevation;
    float m_offset;
    bool m_stitchFlat;
    std::vector<TerrainVertex> m_vertices;
    std::vector<std::uint32_t> m_indices;
    size_t m_batchStart = 0;
    std::vector<QVector2D> m_uv;
    std::map<std::pair<float, float>, std::uint32_t> m_lookup;
};
}  // namespace

CoastalTerrain::CoastalTerrain(TerrainParameters parameters, const TerrainContours& contours, bool inlandWaterEnabled,
                               bool landBoard)
    : m_terrain(parameters), m_landBoard(landBoard)
{
    if (landBoard && parameters.maximumElevationMetres != 0)
        throw std::invalid_argument("The land board requires flat terrain");
    const QPainterPath coast = contourPath(contours.coast).united(contourPath(contours.reclaimed)).simplified();
    const QPainterPath water = contourPath(contours.water);
    if (coast.isEmpty() || coast.boundingRect().width() <= 0 || coast.boundingRect().height() <= 0)
        throw std::invalid_argument("The 3D preview requires nonempty land polygons");
    const auto coastBounds = coast.boundingRect();
    const double margin = std::max(1000.0, std::max(coastBounds.width(), coastBounds.height()) * 0.03);
    parameters.mapBounds = coastBounds.adjusted(-margin, -margin, margin, margin);
    if (parameters.mapBounds.width() / ShoreWidth > std::numeric_limits<int>::max() - 2
        || parameters.mapBounds.height() / ShoreWidth > std::numeric_limits<int>::max() - 2)
        throw std::invalid_argument("Terrain coast bounds exceed shoreline index limits");
    m_terrain = SyntheticTerrain(parameters);
    QPainterPath domain;
    domain.addRect(parameters.mapBounds);
    // Coast lies inside the domain; reuse its exact rings for the OddEven complement.
    m_sea = domain;
    m_sea.addPath(coast);
    m_sea.setFillRule(Qt::OddEvenFill);
    indexBoundary(coast, 0);

    const QPainterPath inland = inlandWaterEnabled ? coast.intersected(water).simplified() : QPainterPath();
    m_land = coast;
    m_land.addPath(inland);
    m_land.setFillRule(Qt::OddEvenFill);
    const auto polygons = inland.toSubpathPolygons();
    std::vector<int> depth(polygons.size());
    for (qsizetype i = 0; i < polygons.size(); ++i)
        for (qsizetype j = 0; j < polygons.size(); ++j)
            if (i != j && !polygons[i].isEmpty() && polygons[j].containsPoint(polygons[i].front(), Qt::OddEvenFill))
                ++depth[i];
    for (qsizetype i = 0; i < polygons.size(); ++i)
    {
        if (depth[i] % 2 != 0)
            continue;
        QPainterPath footprint;
        footprint.setFillRule(Qt::OddEvenFill);
        footprint.addPolygon(polygons[i]);
        footprint.closeSubpath();
        for (qsizetype j = 0; j < polygons.size(); ++j)
            if (depth[j] == depth[i] + 1 && polygons[i].containsPoint(polygons[j].front(), Qt::OddEvenFill))
            {
                footprint.addPolygon(polygons[j]);
                footprint.closeSubpath();
            }
        const auto triangles = tessellate(footprint);
        bool hasArea = false;
        for (size_t j = 0; j + 2 < triangles.size(); j += 3)
        {
            const auto& a = triangles[j];
            const auto& b = triangles[j + 1];
            const auto& c = triangles[j + 2];
            hasArea |= (double(b.x) - a.x) * (double(c.y) - a.y) != (double(b.y) - a.y) * (double(c.x) - a.x);
        }
        if (!hasArea)
        {
            ++m_discardedWaterFragments;
            continue;
        }
        float level = parameters.maximumElevationMetres;
        for (const auto& polygon : footprint.toSubpathPolygons())
            for (const auto& point : polygon)
            {
                level = std::min(level, landElevationAt(point.x(), point.y()));
            }
        m_lakes.push_back({footprint, level});
    }
    for (size_t i = 0; i < m_lakes.size(); ++i)
        indexBoundary(m_lakes[i].footprint, static_cast<int>(i + 1));
    if (m_discardedWaterFragments)
        qWarning() << "Terrain clipping discarded" << m_discardedWaterFragments
                   << "zero-area inland-water fragments at float coordinate precision";
}

void CoastalTerrain::indexBoundary(const QPainterPath& path, int region)
{
    const auto& bounds = parameters().mapBounds;
    for (const auto& polygon : path.toSubpathPolygons())
        for (qsizetype i = 0; i < polygon.size(); ++i)
        {
            const auto a = polygon[i];
            const auto b = polygon[(i + 1) % polygon.size()];
            if (a == b)
                continue;
            const size_t index = m_segments.size();
            m_segments.push_back({a, b, region});
            const int firstX = std::floor((std::min(a.x(), b.x()) - bounds.left()) / ShoreWidth);
            const int lastX = std::floor((std::max(a.x(), b.x()) - bounds.left()) / ShoreWidth);
            const int firstY = std::floor((std::min(a.y(), b.y()) - bounds.top()) / ShoreWidth);
            const int lastY = std::floor((std::max(a.y(), b.y()) - bounds.top()) / ShoreWidth);
            for (int y = firstY; y <= lastY; ++y)
                for (int x = firstX; x <= lastX; ++x)
                    m_buckets[{x, y}].push_back(index);
        }
}

std::vector<std::pair<int, double>> CoastalTerrain::boundaryDistances(const QPointF& point) const
{
    const auto& bounds = parameters().mapBounds;
    const int cellX = std::floor((point.x() - bounds.left()) / ShoreWidth);
    const int cellY = std::floor((point.y() - bounds.top()) / ShoreWidth);
    std::vector<std::pair<int, double>> distances;
    for (int y = cellY - 1; y <= cellY + 1; ++y)
        for (int x = cellX - 1; x <= cellX + 1; ++x)
        {
            const auto bucket = m_buckets.find({x, y});
            if (bucket == m_buckets.end())
                continue;
            for (size_t index : bucket->second)
            {
                const auto& segment = m_segments[index];
                const double distance = squaredDistance(point, segment.a, segment.b);
                if (distance >= ShoreWidth * ShoreWidth)
                    continue;
                const auto existing = std::find_if(distances.begin(), distances.end(),
                                                   [&](const auto& value) { return value.first == segment.region; });
                if (existing == distances.end())
                    distances.emplace_back(segment.region, distance);
                else
                    existing->second = std::min(existing->second, distance);
            }
        }
    return distances;
}

float CoastalTerrain::elevationAt(double mapX, double mapY) const
{
    // Validate coordinates before converting them into shoreline bucket indices.
    m_terrain.elevationAt(mapX, mapY);
    const QPointF point(mapX, mapY);
    for (const auto& lake : m_lakes)
        if (lake.footprint.contains(point))
            return lake.elevation;
    if (!m_land.contains(point))
    {
        const auto boundary = boundaryDistances(point);
        for (const auto& [region, squared] : boundary)
            if (squared < 0.0001)
                return region == 0 ? 0 : m_lakes[region - 1].elevation;
        return 0;
    }
    return landElevationAt(mapX, mapY);
}

float CoastalTerrain::landElevationAt(double mapX, double mapY) const
{
    const double raw = m_terrain.elevationAt(mapX, mapY);
    const auto distances = boundaryDistances(QPointF(mapX, mapY));
    double sum = raw;
    double weights = 1;
    for (const auto& [region, squared] : distances)
    {
        const double level = region == 0 ? 0 : m_lakes[region - 1].elevation;
        if (squared < 0.0001)
            return level;
        const double distance = std::sqrt(squared);
        const double weight = std::pow((ShoreWidth - distance) / distance, 2);
        sum += weight * level;
        weights += weight;
    }
    return sum / weights;
}

std::shared_ptr<const TerrainMesh> CoastalTerrain::generateSeaWaveMesh(const std::atomic<bool>* cancelled) const
{
    const auto& bounds = parameters().mapBounds;
    constexpr int gridResolution = 256;
    const double spacing = std::max(bounds.width(), bounds.height()) / gridResolution;
    const int columns = std::ceil(bounds.width() / spacing);
    const int rows = std::ceil(bounds.height() / spacing);
    const double dx = bounds.width() / columns;
    const double dy = bounds.height() / rows;
    MeshBuilder sea(*this, true, 0, 0, true);
    for (int column = 0; column < columns; ++column)
    {
        if (cancelled && cancelled->load())
            return {};
        const double x = bounds.left() + column * dx;
        QPainterPath strip;
        strip.addRect(QRectF(x, bounds.top(), dx, bounds.height()));
        const QPainterPath columnSea = m_sea.intersected(strip);
        if (columnSea.isEmpty())
            continue;
        for (int row = 0; row < rows; ++row)
        {
            if (cancelled && cancelled->load())
                return {};
            const double y = bounds.top() + row * dy;
            const QRectF cellBounds(x, y, dx, dy);
            if (!columnSea.intersects(cellBounds))
                continue;
            QPainterPath cell;
            cell.addRect(cellBounds);
            const bool full = columnSea.contains(cell);
            const QPainterPath clipped = full ? QPainterPath() : columnSea.intersected(cell);
            if (full)
            {
                const Vertex a{float(x), float(y), 0};
                const Vertex b{float(x + dx), float(y), 0};
                const Vertex c{float(x), float(y + dy), 0};
                const Vertex d{float(x + dx), float(y + dy), 0};
                sea.triangle(a, b, c, false);
                sea.triangle(b, d, c, false);
            }
            else
            {
                const auto triangles = tessellate(clipped);
                for (size_t i = 0; i + 2 < triangles.size(); i += 3)
                    sea.triangle(triangles[i], triangles[i + 1], triangles[i + 2], false);
            }
        }
    }
    return sea.mesh();
}

CoastalTerrainMeshes CoastalTerrain::generateMeshes(const std::atomic<bool>* cancelled,
                                                    const LandBatchCallback& publishLand) const
{
    if (publishLand && !m_landBoard)
        throw std::invalid_argument("Progressive land batches require the flat land board");
    MeshBuilder land(*this, false, 0, m_landBoard ? BoardHeightMetres : 0);
    const auto& bounds = parameters().mapBounds;
    const double dx = bounds.width() / (parameters().columns - 1);
    const double dy = bounds.height() / (parameters().rows - 1);
    for (int column = 0; column < parameters().columns - 1; ++column)
    {
        if (cancelled && cancelled->load())
            return {{}, {}, {}, {}, true, {}};
        const double x = bounds.left() + column * dx;
        QPainterPath strip;
        strip.addRect(QRectF(x, bounds.top(), dx, bounds.height()));
        const QPainterPath columnLand = m_land.intersected(strip);
        if (columnLand.isEmpty())
            continue;
        for (int row = 0; row < parameters().rows - 1; ++row)
        {
            if (cancelled && cancelled->load())
                return {{}, {}, {}, {}, true, {}};
            QPainterPath cell;
            const double y = bounds.top() + row * dy;
            cell.addRect(QRectF(x, y, dx, dy));
            if (columnLand.contains(cell))
            {
                const Vertex a{static_cast<float>(x), static_cast<float>(y), 0};
                const Vertex b{static_cast<float>(x + dx), static_cast<float>(y), 0};
                const Vertex c{static_cast<float>(x), static_cast<float>(y + dy), 0};
                const Vertex d{static_cast<float>(x + dx), static_cast<float>(y + dy), 0};
                land.triangle(a, b, c, false);
                land.triangle(b, d, c, false);
            }
            else
            {
                const auto triangles = tessellate(columnLand.intersected(cell));
                for (size_t i = 0; i + 2 < triangles.size(); i += 3)
                    land.triangle(triangles[i], triangles[i + 1], triangles[i + 2], true);
            }
        }
        if (publishLand && (column % 4 == 3 || column == parameters().columns - 2))
        {
            if (cancelled && cancelled->load())
                return {{}, {}, {}, {}, true, {}};
            if (auto batch = land.takeBatch())
                publishLand(std::move(batch));
            if (cancelled && cancelled->load())
                return {{}, {}, {}, {}, true, {}};
        }
    }
    if (publishLand)
        if (auto batch = land.takeBatch())
            publishLand(std::move(batch));
    if (cancelled && cancelled->load())
        return {{}, {}, {}, {}, true, {}};
    CoastalTerrainMeshes result;
    result.land = land.mesh();
    if (!result.land)
        throw std::runtime_error("Coastline clipping produced no land triangles");
    if (m_landBoard)
    {
        std::vector<TerrainVertex> vertices;
        std::vector<QVector2D> uv;
        std::vector<std::uint32_t> indices;
        for (const auto& polygon : m_land.simplified().toSubpathPolygons())
            for (qsizetype i = 0; i < polygon.size(); ++i)
            {
                if (cancelled && cancelled->load())
                    return {{}, {}, {}, {}, true, {}};
                const auto a = polygon[i];
                const auto b = polygon[(i + 1) % polygon.size()];
                const QVector3D bottomA(float(a.x()), 0, -float(a.y()));
                const QVector3D bottomB(float(b.x()), 0, -float(b.y()));
                if (bottomA == bottomB)
                    continue;
                if (vertices.size() > std::numeric_limits<std::uint32_t>::max() - 4)
                    throw std::length_error("Land edges exceed 32-bit vertex indices");
                const QVector3D normal = QVector3D::crossProduct(bottomB - bottomA, QVector3D(0, 1, 0)).normalized();
                const auto first = static_cast<std::uint32_t>(vertices.size());
                vertices.insert(vertices.end(), {{bottomA, normal},
                                                 {bottomB, normal},
                                                 {bottomA + QVector3D(0, BoardHeightMetres, 0), normal},
                                                 {bottomB + QVector3D(0, BoardHeightMetres, 0), normal}});
                uv.insert(uv.end(), {{0, 0}, {1, 0}, {0, 1}, {1, 1}});
                indices.insert(indices.end(), {first, first + 1, first + 2, first + 1, first + 3, first + 2});
            }
        if (!indices.empty())
            result.landEdges =
                std::make_shared<const TerrainMesh>(std::move(vertices), std::move(indices), std::move(uv));
    }
    if (cancelled && cancelled->load())
        return {{}, {}, {}, {}, true, {}};
    MeshBuilder sea(*this, true);
    const auto seaTriangles = tessellate(m_sea);
    for (size_t i = 0; i + 2 < seaTriangles.size(); i += 3)
        sea.triangle(seaTriangles[i], seaTriangles[i + 1], seaTriangles[i + 2], false);
    result.sea = sea.mesh();
    std::vector<TerrainVertex> waterVertices;
    std::vector<QVector2D> waterUV;
    std::vector<std::uint32_t> waterIndices;
    for (const auto& lake : m_lakes)
    {
        if (cancelled && cancelled->load())
            return {{}, {}, {}, {}, true, {}};
        MeshBuilder water(*this, true, lake.elevation);
        const auto triangles = tessellate(lake.footprint);
        for (size_t i = 0; i + 2 < triangles.size(); i += 3)
            water.triangle(triangles[i], triangles[i + 1], triangles[i + 2], false);
        const auto mesh = water.mesh();
        if (!mesh)
            throw std::runtime_error("Inland-water clipping produced an empty lake mesh");
        if (mesh->vertices().size() > std::numeric_limits<std::uint32_t>::max() - waterVertices.size())
            throw std::length_error("Inland water exceeds 32-bit vertex indices");
        const auto offset = static_cast<std::uint32_t>(waterVertices.size());
        waterVertices.insert(waterVertices.end(), mesh->vertices().begin(), mesh->vertices().end());
        waterUV.insert(waterUV.end(), mesh->textureCoordinates().begin(), mesh->textureCoordinates().end());
        for (auto index : mesh->indices())
            waterIndices.push_back(offset + index);
    }
    if (!waterIndices.empty())
        result.inlandWater =
            std::make_shared<const TerrainMesh>(std::move(waterVertices), std::move(waterIndices), std::move(waterUV));
    return result;
}
