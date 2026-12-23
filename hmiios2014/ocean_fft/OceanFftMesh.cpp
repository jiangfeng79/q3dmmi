#include "OceanFftMesh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {
constexpr std::size_t maximumTriangles = 300000;
constexpr std::uint32_t noVertex = std::numeric_limits<std::uint32_t>::max();

std::uint64_t edgeKey(std::uint32_t a, std::uint32_t b)
{
    if (a > b)
        std::swap(a, b);
    return (std::uint64_t(a) << 32) | b;
}

bool needsSplit(const TerrainVertex& a, const TerrainVertex& b, double spacing)
{
    return std::hypot(double(a.position.x()) - b.position.x(),
                      double(a.position.z()) - b.position.z()) > spacing;
}
}

std::shared_ptr<const TerrainMesh> buildOceanFftMesh(const std::shared_ptr<const TerrainMesh>& mesh,
                                                    const std::atomic<bool>* cancelled)
{
    if (!mesh)
        return {};
    const auto triangleLimit = std::max(maximumTriangles, mesh->indices().size() / 3);

    std::unordered_map<std::uint64_t, unsigned> counts;
    for (std::size_t i = 0; i < mesh->indices().size(); i += 3)
        for (std::size_t j = 0; j < 3; ++j)
            ++counts[edgeKey(mesh->indices()[i + j], mesh->indices()[i + (j + 1) % 3])];
    std::unordered_set<std::uint64_t> originalBoundary;
    for (const auto& [edge, count] : counts)
        if (count == 1)
            originalBoundary.insert(edge);

    const auto extent = mesh->boundsMaximum() - mesh->boundsMinimum();
    double spacing = std::max(80.0, std::hypot(extent.x(), extent.z()) / 256.0);
    for (;; spacing *= 2)
    {
        auto vertices = mesh->vertices();
        auto uv = mesh->textureCoordinates();
        if (uv.empty())
            uv.resize(vertices.size());
        auto indices = mesh->indices();
        auto boundary = originalBoundary;
        for (auto& coordinate : uv)
            coordinate.setY(1);
        for (const auto edge : boundary)
        {
            uv[std::uint32_t(edge >> 32)].setY(0);
            uv[std::uint32_t(edge)].setY(0);
        }

        bool retry = false;
        for (;;)
        {
            if (cancelled && cancelled->load())
                return {};
            std::size_t nextCount = 0;
            bool anySplit = false;
            std::unordered_set<std::uint64_t> blocked;
            for (std::size_t i = 0; i < indices.size(); i += 3)
            {
                const auto& a = vertices[indices[i]].position;
                const auto& b = vertices[indices[i + 1]].position;
                const auto& c = vertices[indices[i + 2]].position;
                const double cross = (double(b.x()) - a.x()) * (double(c.z()) - a.z())
                                   - (double(b.z()) - a.z()) * (double(c.x()) - a.x());
                const double coordinate = std::max({std::abs(double(a.x())), std::abs(double(a.z())),
                                                    std::abs(double(b.x())), std::abs(double(b.z())),
                                                    std::abs(double(c.x())), std::abs(double(c.z())), 1.0});
                const double longest = std::max({std::hypot(double(a.x()) - b.x(), double(a.z()) - b.z()),
                                                 std::hypot(double(b.x()) - c.x(), double(b.z()) - c.z()),
                                                 std::hypot(double(c.x()) - a.x(), double(c.z()) - a.z())});
                if (std::abs(cross) <= coordinate * std::numeric_limits<float>::epsilon() * longest * 8)
                    for (int j = 0; j < 3; ++j)
                        blocked.insert(edgeKey(indices[i + j], indices[i + (j + 1) % 3]));
            }
            for (std::size_t i = 0; i < indices.size(); i += 3)
            {
                if ((i % 3072) == 0 && cancelled && cancelled->load())
                    return {};
                unsigned splitCount = 0;
                for (std::size_t j = 0; j < 3; ++j)
                    splitCount += !blocked.contains(edgeKey(indices[i + j], indices[i + (j + 1) % 3]))
                               && needsSplit(vertices[indices[i + j]], vertices[indices[i + (j + 1) % 3]], spacing);
                anySplit |= splitCount != 0;
                nextCount += 1 + splitCount;
                if (nextCount > triangleLimit)
                    break;
            }
            if (nextCount > triangleLimit)
            {
                retry = true;
                break;
            }
            if (!anySplit)
                return std::make_shared<const TerrainMesh>(std::move(vertices), std::move(indices), std::move(uv));

            std::unordered_map<std::uint64_t, std::uint32_t> midpoints;
            std::vector<std::uint32_t> next;
            next.reserve(nextCount * 3);
            const auto midpoint = [&](std::uint32_t a, std::uint32_t b) {
                if (blocked.contains(edgeKey(a, b)) || !needsSplit(vertices[a], vertices[b], spacing))
                    return noVertex;
                const auto edge = edgeKey(a, b);
                const auto found = midpoints.find(edge);
                if (found != midpoints.end())
                    return found->second;
                const auto index = static_cast<std::uint32_t>(vertices.size());
                const auto position = (vertices[a].position + vertices[b].position) * 0.5f;
                vertices.push_back({position, QVector3D(0, 1, 0)});
                const bool onBoundary = boundary.erase(edge) != 0;
                uv.push_back(QVector2D((uv[a].x() + uv[b].x()) * 0.5f, onBoundary ? 0.0f : 1.0f));
                if (onBoundary)
                {
                    boundary.insert(edgeKey(a, index));
                    boundary.insert(edgeKey(index, b));
                }
                midpoints.emplace(edge, index);
                return index;
            };
            const auto triangle = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c) {
                next.insert(next.end(), {a, b, c});
            };
            for (std::size_t i = 0; i < indices.size(); i += 3)
            {
                if ((i % 3072) == 0 && cancelled && cancelled->load())
                    return {};
                const std::array<std::uint32_t, 3> v{indices[i], indices[i + 1], indices[i + 2]};
                const std::array<std::uint32_t, 3> m{midpoint(v[0], v[1]), midpoint(v[1], v[2]),
                                                     midpoint(v[2], v[0])};
                const int splits = int(m[0] != noVertex) + int(m[1] != noVertex) + int(m[2] != noVertex);
                if (splits == 0)
                    triangle(v[0], v[1], v[2]);
                else if (splits == 1)
                {
                    const int j = m[0] != noVertex ? 0 : (m[1] != noVertex ? 1 : 2);
                    triangle(v[j], m[j], v[(j + 2) % 3]);
                    triangle(m[j], v[(j + 1) % 3], v[(j + 2) % 3]);
                }
                else if (splits == 2)
                {
                    const int j = m[0] != noVertex && m[1] != noVertex ? 0
                                : (m[1] != noVertex && m[2] != noVertex ? 1 : 2);
                    const auto a = v[j], b = v[(j + 1) % 3], c = v[(j + 2) % 3];
                    const auto ab = m[j], bc = m[(j + 1) % 3];
                    triangle(a, ab, c);
                    triangle(ab, bc, c);
                    triangle(ab, b, bc);
                }
                else
                {
                    triangle(v[0], m[0], m[2]);
                    triangle(m[0], v[1], m[1]);
                    triangle(m[2], m[1], v[2]);
                    triangle(m[0], m[1], m[2]);
                }
            }
            indices.swap(next);
        }
        if (!retry)
            throw std::runtime_error("Unable to refine ocean mesh");
    }
}
