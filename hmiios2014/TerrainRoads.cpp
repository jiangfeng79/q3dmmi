#include "TerrainRoads.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <stdexcept>

namespace
{
constexpr int gridSize = 128;
constexpr int shapeArc = 3;
constexpr double maximumSegmentLength = 50.0;
}

namespace
{
struct Triangle
{
    const TerrainMesh* mesh;
    std::uint32_t index;
};
}

class TerrainSurfaceIndex
{
public:
    TerrainSurfaceIndex(const CoastalTerrainMeshes& terrain, const std::atomic<bool>* cancelled)
        : m_terrain(terrain), m_minimum(std::numeric_limits<float>::max(), 0, std::numeric_limits<float>::max()),
          m_maximum(std::numeric_limits<float>::lowest(), 0, std::numeric_limits<float>::lowest()),
          m_cells(gridSize * gridSize)
    {
        for (const auto& mesh : {terrain.land, terrain.sea, terrain.inlandWater})
        {
            if (!mesh)
                continue;
            m_minimum.setX(std::min(m_minimum.x(), mesh->boundsMinimum().x()));
            m_minimum.setZ(std::min(m_minimum.z(), mesh->boundsMinimum().z()));
            m_maximum.setX(std::max(m_maximum.x(), mesh->boundsMaximum().x()));
            m_maximum.setZ(std::max(m_maximum.z(), mesh->boundsMaximum().z()));
        }
        if (!(m_maximum.x() > m_minimum.x()) || !(m_maximum.z() > m_minimum.z()))
            throw std::invalid_argument("Road draping requires terrain with valid horizontal bounds");
        for (const auto& mesh : {terrain.land, terrain.sea, terrain.inlandWater})
        {
            if (!mesh)
                continue;
            const auto& vertices = mesh->vertices();
            const auto& indices = mesh->indices();
            for (std::size_t i = 0; i < indices.size(); i += 3)
            {
                if (cancelled && cancelled->load())
                    return;
                const auto& a = vertices[indices[i]].position;
                const auto& b = vertices[indices[i + 1]].position;
                const auto& c = vertices[indices[i + 2]].position;
                const int x0 = cellX(std::min({a.x(), b.x(), c.x()}));
                const int x1 = cellX(std::max({a.x(), b.x(), c.x()}));
                const int z0 = cellZ(std::min({a.z(), b.z(), c.z()}));
                const int z1 = cellZ(std::max({a.z(), b.z(), c.z()}));
                for (int z = z0; z <= z1; ++z)
                    for (int x = x0; x <= x1; ++x)
                        m_cells[z * gridSize + x].push_back({mesh.get(), static_cast<std::uint32_t>(i)});
            }
        }
    }

    std::optional<float> height(double x, double z) const
    {
        if (x < m_minimum.x() || x > m_maximum.x() || z < m_minimum.z() || z > m_maximum.z())
            return std::nullopt;
        std::optional<float> highest;
        for (const Triangle& triangle : m_cells[cellZ(z) * gridSize + cellX(x)])
        {
            const auto& indices = triangle.mesh->indices();
            const auto& vertices = triangle.mesh->vertices();
            const auto& a = vertices[indices[triangle.index]].position;
            const auto& b = vertices[indices[triangle.index + 1]].position;
            const auto& c = vertices[indices[triangle.index + 2]].position;
            const double denominator = (b.z() - c.z()) * (a.x() - c.x())
                                     + (c.x() - b.x()) * (a.z() - c.z());
            if (std::abs(denominator) < 1e-12)
                continue;
            const double u = ((b.z() - c.z()) * (x - c.x()) + (c.x() - b.x()) * (z - c.z())) / denominator;
            const double v = ((c.z() - a.z()) * (x - c.x()) + (a.x() - c.x()) * (z - c.z())) / denominator;
            if (u < -1e-6 || v < -1e-6 || u + v > 1.0 + 1e-6)
                continue;
            const float y = static_cast<float>(u * a.y() + v * b.y() + (1.0 - u - v) * c.y());
            if (!highest || y > *highest)
                highest = y;
        }
        return highest;
    }

private:
    int cellX(double x) const
    {
        const double cell = (x - m_minimum.x()) / (m_maximum.x() - m_minimum.x()) * gridSize;
        return static_cast<int>(std::clamp(cell, 0.0, double(gridSize - 1)));
    }
    int cellZ(double z) const
    {
        const double cell = (z - m_minimum.z()) / (m_maximum.z() - m_minimum.z()) * gridSize;
        return static_cast<int>(std::clamp(cell, 0.0, double(gridSize - 1)));
    }
    CoastalTerrainMeshes m_terrain;
    QVector3D m_minimum;
    QVector3D m_maximum;
    std::vector<std::vector<Triangle>> m_cells;
};

std::shared_ptr<const TerrainSurfaceIndex> buildTerrainSurfaceIndex(
    const CoastalTerrainMeshes& terrain, const std::atomic<bool>* cancelled)
{
    return std::make_shared<const TerrainSurfaceIndex>(terrain, cancelled);
}

std::optional<float> terrainSurfaceHeight(const TerrainSurfaceIndex& index, double x, double z)
{
    return index.height(x, z);
}

TerrainRoadMesh generateTerrainRoads(const LayerGeometry& roads, const CoastalTerrainMeshes& terrain,
                                     float width, const std::atomic<bool>* cancelled, float heightOffset)
{
    if (!std::isfinite(width) || width <= 0)
        throw std::invalid_argument("Road width must be finite and positive");
    if (!std::isfinite(heightOffset))
        throw std::invalid_argument("Road height offset must be finite");
    if (!terrain.land)
        throw std::invalid_argument("Road draping requires a published land mesh");
    TerrainSurfaceIndex surface(terrain, cancelled);
    TerrainRoadMesh result;
    if (cancelled && cancelled->load())
    {
        result.cancelled = true;
        return result;
    }
    std::vector<TerrainVertex> vertices;
    std::vector<std::uint32_t> indices;
    const int ringCount = std::min(static_cast<int>(roads.renderType.size()),
                                   static_cast<int>(roads.rings.size()) - 1);
    for (int ring = 0; ring < ringCount; ++ring)
    {
        if (roads.renderType[ring] != shapeArc)
            continue;
        const int begin = roads.rings[ring];
        const int end = roads.rings[ring + 1];
        if (begin < 0 || end < begin || end > static_cast<int>(roads.vertices.size()))
            throw std::invalid_argument("Road geometry contains an invalid ring");
        for (int i = begin + 1; i < end; ++i)
        {
            if (cancelled && cancelled->load())
            {
                result.cancelled = true;
                return result;
            }
            const auto& a = roads.vertices[i - 1];
            const auto& b = roads.vertices[i];
            if (!std::isfinite(a.x) || !std::isfinite(a.y) || !std::isfinite(b.x) || !std::isfinite(b.y))
                throw std::invalid_argument("Road geometry contains non-finite coordinates");
            const double dx = double(b.x) - a.x;
            const double dz = double(a.y) - b.y;
            const double length = std::hypot(dx, dz);
            if (length == 0)
                continue;
            const double count = std::ceil(length / maximumSegmentLength);
            if (count > 1000000)
                throw std::invalid_argument("Road segment exceeds the supported length");
            const int pieces = static_cast<int>(count);
            const double sideX = -dz / length * width / 2;
            const double sideZ = dx / length * width / 2;
            for (int piece = 0; piece < pieces; ++piece)
            {
                if (cancelled && cancelled->load())
                {
                    result.cancelled = true;
                    return result;
                }
                const double t0 = double(piece) / pieces;
                const double t1 = double(piece + 1) / pieces;
                const double x0 = a.x + dx * t0;
                const double z0 = -a.y + dz * t0;
                const double x1 = a.x + dx * t1;
                const double z1 = -a.y + dz * t1;
                const std::array<QPointF, 4> corners{
                    QPointF(x0 + sideX, z0 + sideZ), QPointF(x0 - sideX, z0 - sideZ),
                    QPointF(x1 + sideX, z1 + sideZ), QPointF(x1 - sideX, z1 - sideZ)};
                std::array<float, 4> heights;
                bool covered = true;
                for (std::size_t j = 0; j < corners.size(); ++j)
                {
                    const auto y = surface.height(corners[j].x(), corners[j].y());
                    if (!y)
                    {
                        covered = false;
                        break;
                    }
                    heights[j] = *y + heightOffset;
                }
                if (!covered)
                {
                    ++result.skippedSegments;
                    continue;
                }
                if (vertices.size() > std::numeric_limits<std::uint32_t>::max() - 4)
                    throw std::length_error("Road mesh exceeds 32-bit index capacity");
                const auto first = static_cast<std::uint32_t>(vertices.size());
                for (std::size_t j = 0; j < corners.size(); ++j)
                    vertices.push_back({QVector3D(corners[j].x(), heights[j], corners[j].y()), QVector3D(0, 1, 0)});
                indices.insert(indices.end(), {first, first + 2, first + 1, first + 1, first + 2, first + 3});
            }
        }
    }
    if (!indices.empty())
        result.mesh = std::make_shared<const TerrainMesh>(std::move(vertices), std::move(indices));
    return result;
}
