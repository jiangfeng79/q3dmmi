#include <QCoreApplication>
#include <QDebug>
#include <QElapsedTimer>

#include "CoastalTerrain.h"
#include "TerrainRoads.h"
#include "ocean_fft/OceanFftMesh.h"
#include "polygonTessellator.h"

#ifdef COASTAL_MAP_TEST
#include "layerParser.h"
#endif

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <unordered_map>

namespace
{
std::shared_ptr<const LayerGeometry> polygons(const std::vector<std::vector<Vertex>>& rings)
{
    auto geometry = std::make_shared<LayerGeometry>();
    geometry->rings.push_back(0);
    for (const auto& ring : rings)
    {
        geometry->vertices.insert(geometry->vertices.end(), ring.begin(), ring.end());
        geometry->rings.push_back(static_cast<int>(geometry->vertices.size()));
        geometry->renderType.push_back(5);
    }
    return geometry;
}

double area(const TerrainMesh& mesh)
{
    double sum = 0;
    for (size_t i = 0; i < mesh.indices().size(); i += 3)
    {
        const auto& a = mesh.vertices()[mesh.indices()[i]].position;
        const auto& b = mesh.vertices()[mesh.indices()[i + 1]].position;
        const auto& c = mesh.vertices()[mesh.indices()[i + 2]].position;
        const double face = (static_cast<double>(b.x()) - a.x()) * (static_cast<double>(c.z()) - a.z())
                            - (static_cast<double>(b.z()) - a.z()) * (static_cast<double>(c.x()) - a.x());
        if (!(face < 0))
            throw std::runtime_error("Clipped triangles must face upward");
        sum -= face / 2;
    }

    return sum;
}

double pathArea(const QPainterPath& path)
{
    std::vector<Vertex> vertices;
    std::vector<PolygonRingRange> rings;
    for (const auto& polygon : path.toSubpathPolygons())
    {
        const int start = static_cast<int>(vertices.size());
        for (const auto& point : polygon)
            vertices.push_back({float(point.x()), float(point.y()), 0});
        rings.push_back({start, static_cast<int>(vertices.size())});
    }
    const auto triangles = triangulatePolygonRings(vertices, rings);
    double sum = 0;
    for (size_t i = 0; i < triangles.size(); i += 3)
    {
        const auto& a = triangles[i];
        const auto& b = triangles[i + 1];
        const auto& c = triangles[i + 2];
        sum += std::abs((double(b.x) - a.x) * (double(c.y) - a.y) - (double(b.y) - a.y) * (double(c.x) - a.x)) / 2;
    }
    return sum;
}

bool testLandNormals(const TerrainMesh& mesh, const TerrainParameters& parameters)
{
    const double maximumHeight = double(parameters.maximumElevationMetres) * parameters.verticalExaggeration;
    const double minimumNormalY =
        1
        / std::hypot(maximumHeight * (parameters.columns - 1) / parameters.mapBounds.width(), 1.0,
                     maximumHeight * (parameters.rows - 1) / parameters.mapBounds.height());
    for (const auto& vertex : mesh.vertices())
    {
        if (vertex.normal.y() < minimumNormalY - 0.00001)
        {
            qCritical() << "Land shading must not amplify slopes below the mesh resolution" << vertex.position
                        << vertex.normal << minimumNormalY;
            return false;
        }
    }
    return true;
}

bool testCellSeams(const TerrainMesh& mesh)
{
    std::map<std::pair<std::uint32_t, std::uint32_t>, int> counts;
    for (size_t i = 0; i < mesh.indices().size(); i += 3)
        for (size_t j = 0; j < 3; ++j)
        {
            const auto a = mesh.indices()[i + j];
            const auto b = mesh.indices()[i + (j + 1) % 3];
            ++counts[std::minmax(a, b)];
        }
    struct Edge
    {
        double first, last, firstHeight, lastHeight;
    };
    std::map<std::pair<int, float>, std::vector<Edge>> lines;
    for (const auto& [indices, count] : counts)
    {
        if (count != 1)
            continue;
        const auto& a = mesh.vertices()[indices.first].position;
        const auto& b = mesh.vertices()[indices.second].position;
        for (int axis : {0, 2})
        {
            if (a[axis] != b[axis])
                continue;
            const int along = 2 - axis;
            if (a[along] < b[along])
                lines[{axis, a[axis]}].push_back({a[along], b[along], a.y(), b.y()});
            else
                lines[{axis, a[axis]}].push_back({b[along], a[along], b.y(), a.y()});
        }
    }
    for (auto& [line, edges] : lines)
    {
        std::sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) { return a.first < b.first; });
        for (size_t i = 0; i < edges.size(); ++i)
            for (size_t j = i + 1; j < edges.size() && edges[j].first < edges[i].last; ++j)
            {
                const double first = std::max(edges[i].first, edges[j].first);
                const double last = std::min(edges[i].last, edges[j].last);
                if (last <= first)
                    continue;
                for (const double coordinate : {first, last})
                {
                    const auto height = [&](const Edge& edge) {
                        return std::lerp(edge.firstHeight, edge.lastHeight,
                                         (coordinate - edge.first) / (edge.last - edge.first));
                    };
                    if (std::abs(height(edges[i]) - height(edges[j])) > 0.01)
                    {
                        qCritical() << "Adjacent terrain cell edges must meet without vertical cracks" << line.first
                                    << line.second << coordinate << height(edges[i]) << height(edges[j]);
                        return false;
                    }
                }
            }
    }
    return true;
}

bool testCoastalLakeLevel()
{
    const TerrainContours contours{polygons({{{0, 0, 0}, {4000, 0, 0}, {4000, 4000, 0}, {0, 4000, 0}}}), polygons({}),
                                   polygons({{{10, 1000, 0}, {20, 1000, 0}, {20, 1500, 0}, {10, 1500, 0}}})};
    CoastalTerrain terrain(TerrainParameters{}, contours);
    if (terrain.lakes().size() != 1 || terrain.lakes()[0].elevation > 0.02
        || terrain.elevationAt(10, 1200) != terrain.lakes()[0].elevation)
    {
        qCritical() << "Coastal water levels must follow the sea taper instead of creating artificial cliffs";
        return false;
    }
    return true;
}

bool testLandOverlayClipping()
{
    std::vector<TerrainVertex> vertices;
    for (int z = 0; z < 3; ++z)
        for (int x = 0; x < 3; ++x)
            vertices.push_back({QVector3D(x, x == 1 && z == 1 ? 10 : 0, z), QVector3D(0, 1, 0)});
    std::vector<std::uint32_t> indices;
    for (int z = 0; z < 2; ++z)
    {
        for (int x = 0; x < 2; ++x)
        {
            if (x == 1 && z == 1)
                continue;
            const std::uint32_t a = z * 3 + x;
            indices.insert(indices.end(), {a, a + 3, a + 1, a + 1, a + 3, a + 4});
        }
    }
    CoastalTerrainMeshes meshes;
    meshes.land = std::make_shared<TerrainMesh>(std::move(vertices), std::move(indices));
    const auto index = buildTerrainLandSurfaceIndex(meshes);
    const std::array cases{
        std::pair{std::array{QVector3D(-1, 0, -1), QVector3D(5, 0, -1), QVector3D(-1, 0, 5)}, 3.0},
        std::pair{std::array{QVector3D(0, 0, 0), QVector3D(1.5, 0, 0), QVector3D(0, 0, 1.5)}, 1.125}};
    for (const auto& [covering, expectedArea] : cases)
    {
        for (bool reverse : {false, true})
        {
            auto source = covering;
            if (reverse)
                std::swap(source[1], source[2]);
            const auto clipped = clipTriangleToTerrainLand(*index, source);
            double totalArea = 0;
            for (const auto& triangle : clipped)
            {
                const auto& a = triangle[0];
                const auto& b = triangle[1];
                const auto& c = triangle[2];
                totalArea += std::abs((double(b.x()) - a.x()) * (double(c.z()) - a.z())
                                      - (double(b.z()) - a.z()) * (double(c.x()) - a.x()))
                             / 2;
                const QVector3D center = (a + b + c) / 3;
                const auto hit = meshes.land->intersectRay({center.x(), 100, center.z()}, {0, -1, 0}, 200, true);
                if (!hit || std::abs(hit->position.y() - center.y()) > 0.0001)
                {
                    qCritical() << "Land-use triangles must follow the terrain surface" << center;
                    return false;
                }
            }
            if (std::abs(totalArea - expectedArea) > 0.0001)
            {
                qCritical() << "Land-use clipping must preserve land coverage and exclude water" << totalArea
                            << expectedArea;
                return false;
            }
        }
    }
    const std::array<QVector3D, 3> water{QVector3D(1.2f, 0, 1.2f), QVector3D(1.8f, 0, 1.2f), QVector3D(1.2f, 0, 1.8f)};
    if (!clipTriangleToTerrainLand(*index, water).empty())
    {
        qCritical() << "Land-use clipping must not fill inland water";
        return false;
    }
    return true;
}

bool testLandBoard()
{
    const TerrainContours contours{polygons({{{0, 0, 0}, {4000, 0, 0}, {4000, 4000, 0}, {0, 4000, 0}},
                                             {{5000, 0, 0}, {5100, 0, 0}, {5100, 100, 0}, {5000, 100, 0}}}),
                                   polygons({}),
                                   polygons({{{1000, 1000, 0}, {2000, 1000, 0}, {2000, 2000, 0}, {1000, 2000, 0}}})};
    TerrainParameters parameters;
    parameters.columns = parameters.rows = 17;
    parameters.maximumElevationMetres = 0;
    parameters.verticalExaggeration = 5;
    const CoastalTerrain terrain(parameters, contours, true, true);
    const auto board = terrain.generateMeshes();
    std::vector<std::shared_ptr<const TerrainMesh>> batches;
    const auto streamed = terrain.generateMeshes(nullptr, [&](auto batch) { batches.push_back(std::move(batch)); });
    double batchArea = 0;
    for (const auto& batch : batches)
    {
        if (batch->boundsMinimum().y() != 3 || batch->boundsMaximum().y() != 3
            || batch->intersectRay({1500, 10, -1500}, {0, -1, 0}, 20))
        {
            qCritical() << "Streamed land must preserve board height and inland-water holes";
            return false;
        }
        batchArea += area(*batch);
    }
    if (batches.size() < 2 || std::abs(batchArea - area(*board.land)) > 1 || area(*batches.front()) >= area(*board.land)
        || streamed.land->indices() != board.land->indices()
        || streamed.land->vertices().size() != board.land->vertices().size())
    {
        qCritical() << "Streaming must publish partial land and preserve the complete stitched mesh";
        return false;
    }
    std::atomic<bool> cancelStream(false);
    int cancelledBatches = 0;
    const auto interrupted = terrain.generateMeshes(&cancelStream, [&](auto) {
        ++cancelledBatches;
        cancelStream.store(true);
    });
    if (!interrupted.cancelled || cancelledBatches != 1 || interrupted.land)
    {
        qCritical() << "Cancelling after a land batch must stop publication and final generation";
        return false;
    }
    if (!board.land || !board.landEdges || !board.sea || !board.inlandWater || board.land->boundsMinimum().y() != 3
        || board.land->boundsMaximum().y() != 3 || board.sea->boundsMaximum().y() != 0
        || board.inlandWater->boundsMaximum().y() != 0)
    {
        qCritical() << "Land board must be exactly three metres above the water regardless of exaggeration";
        return false;
    }
    double edgeLength = 0;
    const auto& vertices = board.landEdges->vertices();
    for (size_t i = 0; i < vertices.size(); i += 4)
    {
        const auto& a = vertices[i];
        const auto& b = vertices[i + 1];
        const auto& topA = vertices[i + 2];
        const auto& topB = vertices[i + 3];
        if (a.position.y() != 0 || b.position.y() != 0 || topA.position - a.position != QVector3D(0, 3, 0)
            || topB.position - b.position != QVector3D(0, 3, 0) || a.normal.y() != 0
            || std::abs(a.normal.length() - 1) > 0.00001)
        {
            qCritical() << "Land board edges must be vertical with horizontal unit normals";
            return false;
        }
        edgeLength += (b.position - a.position).length();
    }
    if (std::abs(edgeLength - 20400) > 0.01)
    {
        qCritical() << "Board edges must cover the coast, island, and lake shore" << edgeLength;
        return false;
    }
    const auto outside = board.landEdges->intersectRay({-10, 1.5f, -250}, {1, 0, 0}, 20, true);
    const auto inside = board.landEdges->intersectRay({10, 1.5f, -250}, {-1, 0, 0}, 20, true);
    const auto lake = board.landEdges->intersectRay({1500, 1.5f, -1500}, {-1, 0, 0}, 1000, true);
    const auto index = buildTerrainSurfaceIndex(board);
    const auto landHeight = terrainSurfaceHeight(*index, 250, -250);
    const auto waterHeight = terrainSurfaceHeight(*index, 1500, -1500);
    if (!outside || !inside || !lake || outside->position.x() != 0 || inside->position.x() != 0
        || lake->position.x() != 1000 || !landHeight || *landHeight != 3 || !waterHeight || *waterHeight != 0)
    {
        qCritical() << "Board faces must be pickable from both sides and surface sampling must follow the raised land";
        return false;
    }
    for (const auto& water : {board.sea, board.inlandWater})
    {
        const auto refined = buildOceanFftMesh(water, nullptr);
        if (!refined || std::abs(area(*refined) - area(*water)) > 1
            || refined->intersectRay({250, 10, -250}, {0, -1, 0}, 20))
        {
            qCritical() << "FFT water meshes must preserve shorelines and exclude land";
            return false;
        }
        const auto seaGrid = terrain.generateSeaWaveMesh();
        const auto waveSea = buildOceanFftMesh(seaGrid, nullptr);
        if (!waveSea || std::abs(area(*waveSea) - area(*board.sea)) > 1
            || waveSea->intersectRay({250, 10, -250}, {0, -1, 0}, 20)
            || !waveSea->intersectRay({-500, 10, -500}, {0, -1, 0}, 20))
        {
            qCritical() << "The gridded sea must preserve the shoreline and water coverage";
            return false;
        }
        std::unordered_map<std::uint64_t, unsigned> seaEdges;
        for (size_t i = 0; i < waveSea->indices().size(); i += 3)
            for (size_t j = 0; j < 3; ++j)
            {
                const auto [a, b] = std::minmax(waveSea->indices()[i + j], waveSea->indices()[i + (j + 1) % 3]);
                ++seaEdges[(std::uint64_t(a) << 32) | b];
            }
        for (const auto& [edge, count] : seaEdges)
        {
            const auto first = std::uint32_t(edge >> 32), second = std::uint32_t(edge);
            const auto a = waveSea->vertices()[first].position;
            const auto b = waveSea->vertices()[second].position;
            const QPointF midpoint((a.x() + b.x()) * 0.5, -(a.z() + b.z()) * 0.5);
            const QPointF direction(b.x() - a.x(), -(b.z() - a.z()));
            const double length = std::hypot(direction.x(), direction.y());
            const QPointF offset(-direction.y() * 0.1 / length, direction.x() * 0.1 / length);
            if (count > 2
                || (count == 1
                    && (waveSea->textureCoordinates()[first].y() != 0 || waveSea->textureCoordinates()[second].y() != 0
                        || (length > 1 && terrain.seaFootprint().contains(midpoint + offset)
                            && terrain.seaFootprint().contains(midpoint - offset)))))
            {
                qCritical() << "Sea grid seams must be stitched and true boundaries pinned";
                return false;
            }
        }
        std::atomic<bool> cancelled(true);
        if (terrain.generateSeaWaveMesh(&cancelled))
        {
            qCritical() << "Sea grid generation must honor cancellation";
            return false;
        }
    }
    const auto filled = CoastalTerrain(parameters, contours, false, true).generateMeshes();
    if (filled.inlandWater || !filled.landEdges
        || filled.landEdges->indices().size() >= board.landEdges->indices().size())
    {
        qCritical() << "Hiding inland water must remove its board edge";
        return false;
    }
    return true;
}

bool testOceanMesh()
{
    const QVector3D normal(0, 1, 0);
    CoastalTerrainMeshes meshes;
    meshes.sea = std::make_shared<const TerrainMesh>(
        std::vector<TerrainVertex>{
            {{0, 0, 0}, normal}, {{1000, 0, 0}, normal}, {{1000, 0, 1000}, normal}, {{0, 0, 1000}, normal}},
        std::vector<std::uint32_t>{0, 2, 1, 0, 3, 2});
    const auto refined = buildOceanFftMesh(meshes.sea, nullptr);
    if (!refined || refined->indices().size() <= meshes.sea->indices().size()
        || std::abs(area(*refined) - area(*meshes.sea)) > 0.01)
    {
        qCritical() << "Ocean mesh refinement must preserve the water footprint";
        return false;
    }
    bool interior = false;
    std::unordered_map<std::uint64_t, unsigned> edges;
    const auto& indices = refined->indices();
    for (std::size_t i = 0; i < indices.size(); i += 3)
        for (std::size_t j = 0; j < 3; ++j)
        {
            const auto [a, b] = std::minmax(indices[i + j], indices[i + (j + 1) % 3]);
            ++edges[(std::uint64_t(a) << 32) | b];
        }
    for (const auto& [edge, count] : edges)
    {
        const auto a = refined->vertices()[std::uint32_t(edge >> 32)].position;
        const auto b = refined->vertices()[std::uint32_t(edge)].position;
        const bool boundary = (a.x() == 0 && b.x() == 0) || (a.x() == 1000 && b.x() == 1000)
                              || (a.z() == 0 && b.z() == 0) || (a.z() == 1000 && b.z() == 1000);
        if (count != (boundary ? 1u : 2u))
        {
            qCritical() << "Ocean mesh refinement must not leave cracks or overlapping edges";
            return false;
        }
    }
    for (std::size_t i = 0; i < refined->vertices().size(); ++i)
    {
        const auto p = refined->vertices()[i].position;
        const auto strength = refined->textureCoordinates()[i].y();
        const bool shore = p.x() == 0 || p.x() == 1000 || p.z() == 0 || p.z() == 1000;
        if (shore && strength != 0)
        {
            qCritical() << "Ocean displacement must vanish at every boundary vertex";
            return false;
        }
        interior |= !shore && strength > 0;
    }
    std::atomic<bool> cancelled(true);
    if (!interior || buildOceanFftMesh(meshes.sea, &cancelled))
    {
        qCritical() << "Ocean mesh must contain movable interior vertices and honor cancellation";
        return false;
    }
    return true;
}

bool testCoverage()
{
    const TerrainContours contours{polygons({{{0, 0, 0}, {4000, 0, 0}, {4000, 4000, 0}, {0, 4000, 0}},
                                             {{500, 500, 0}, {1500, 500, 0}, {1500, 1500, 0}, {500, 1500, 0}},
                                             {{4500, 0, 0}, {4520, 0, 0}, {4520, 20, 0}, {4500, 20, 0}}}),
                                   polygons({}),
                                   polygons({{{2000, 2000, 0}, {3000, 2000, 0}, {3000, 3000, 0}, {2000, 3000, 0}},
                                             {{2400, 2400, 0}, {2600, 2400, 0}, {2600, 2600, 0}, {2400, 2600, 0}}})};
    TerrainParameters parameters;
    parameters.columns = parameters.rows = 17;
    parameters.verticalExaggeration = 5;
    CoastalTerrain terrain(parameters, contours);
    const auto meshes = terrain.generateMeshes();
    const double expectedLand = 4000.0 * 4000 - 1000.0 * 1000 - 1000.0 * 1000 + 200.0 * 200 + 20.0 * 20;
    const double expectedWater = 1000.0 * 1000 - 200.0 * 200;
    if (!meshes.land || !meshes.sea || !meshes.inlandWater || std::abs(area(*meshes.land) - expectedLand) > 2
        || std::abs(area(*meshes.inlandWater) - expectedWater) > 2
        || std::abs(area(*meshes.land) + area(*meshes.sea) + area(*meshes.inlandWater)
                    - terrain.parameters().mapBounds.width() * terrain.parameters().mapBounds.height())
               > 5)
    {
        qCritical() << "Clipped cells must preserve islands, coastal holes and lake islands without coverage gaps";
        return false;
    }
    if (!testLandNormals(*meshes.land, terrain.parameters()))
        return false;
    if (!testCellSeams(*meshes.land))
        return false;
    if (terrain.lakes().size() != 1 || terrain.lakes()[0].elevation <= 0 || terrain.elevationAt(0, 2000) != 0
        || terrain.elevationAt(1000, 1000) != 0 || terrain.elevationAt(2100, 2100) != terrain.lakes()[0].elevation
        || std::abs(terrain.elevationAt(2000, 2500) - terrain.lakes()[0].elevation) > 0.0001
        || std::abs(terrain.elevationAt(2000.01, 2500) - terrain.lakes()[0].elevation) > 0.01)
    {
        qCritical() << "Sea shores must taper to zero and lake shores to their local water elevation";
        return false;
    }
    for (const auto& vertex : meshes.inlandWater->vertices())
        if (vertex.position.y() != terrain.lakes()[0].elevation * 5 || vertex.normal != QVector3D(0, 1, 0))
            return false;
    bool smallIsland = false;
    for (const auto& vertex : meshes.land->vertices())
        smallIsland |= vertex.position.x() >= 4500;
    if (!smallIsland)
        return false;
    CoastalTerrain hidden(parameters, contours, false);
    const auto withoutWater = hidden.generateMeshes();
    if (withoutWater.inlandWater || std::abs(area(*withoutWater.land) - expectedLand - expectedWater) > 2)
    {
        qCritical() << "Disabling Water Area must restore terrain coverage inside lakes";
        return false;
    }
    std::atomic<bool> cancelled(true);
    if (!terrain.generateMeshes(&cancelled).cancelled)
        return false;
    LayerGeometry roads;
    roads.vertices = {{500, 1800, 999}, {3500, 1800, 999}};
    roads.rings = {0, 2};
    roads.renderType = {3};
    const auto roadMesh = generateTerrainRoads(roads, meshes, 8);
    if (!roadMesh.mesh || roadMesh.skippedSegments || roadMesh.mesh->indices().size() < 60 * 6)
    {
        qCritical() << "A long road must be subdivided and draped over terrain";
        return false;
    }
    for (const auto& vertex : roadMesh.mesh->vertices())
    {
        const auto hit = meshes.land->intersectRay(vertex.position + QVector3D(0, 1000, 0), {0, -1, 0}, 2000);
        if (!hit || std::abs(vertex.position.y() - hit->position.y() - 2) > 0.01)
        {
            qCritical() << "Road vertices must follow the actual terrain triangles";
            return false;
        }
    }
    if (generateTerrainRoads(roads, meshes, 8, &cancelled).cancelled == false)
        return false;
    LayerGeometry outside = roads;
    outside.vertices = {{-10000, 1800, 0}, {-9000, 1800, 0}};
    const auto uncovered = generateTerrainRoads(outside, meshes, 8);
    if (uncovered.mesh || uncovered.skippedSegments == 0)
    {
        qCritical() << "Road pieces outside the terrain domain must be reported";
        return false;
    }
    LayerGeometry malformedRoads = roads;
    malformedRoads.rings = {0, 3};
    try
    {
        generateTerrainRoads(malformedRoads, meshes, 8);
        qCritical() << "Invalid road rings must be rejected";
        return false;
    }
    catch (const std::invalid_argument&)
    {
    }
    try
    {
        generateTerrainRoads(roads, meshes, 0);
        qCritical() << "Invalid road widths must be rejected";
        return false;
    }
    catch (const std::invalid_argument&)
    {
    }
    try
    {
        CoastalTerrain invalid(parameters, {});
        qCritical() << "Missing contour snapshots must be rejected";
        return false;
    }
    catch (const std::invalid_argument&)
    {
    }
    try
    {
        terrain.elevationAt(std::numeric_limits<double>::quiet_NaN(), 0);
        qCritical() << "Invalid sampling coordinates must be rejected before spatial indexing";
        return false;
    }
    catch (const std::invalid_argument&)
    {
    }
    auto malformed = std::make_shared<LayerGeometry>(*contours.coast);
    malformed->rings.front() = 1;
    try
    {
        CoastalTerrain invalid(parameters, {malformed, contours.reclaimed, contours.water});
        qCritical() << "Contour rings must start at the first vertex";
        return false;
    }
    catch (const std::invalid_argument&)
    {
    }
    return true;
}

#ifdef COASTAL_MAP_TEST
bool testMap()
{
    ShapefileLayerParser coast("./sgMap/singapore");
    ShapefileLayerParser reclaimed("./sgMap/singapore.osm-polygon", "man_made");
    ShapefileLayerParser water("./sgMap/singapore.osm-waterareas");
    auto base = std::make_shared<const LayerGeometry>(coast.parseBase());
    LayerParser::Options options;
    options.baseProperty = base->property;
    auto lakes = std::make_shared<const LayerGeometry>(water.parse(options));
    options.useWgs84BuildTransform = true;
    auto built = std::make_shared<const LayerGeometry>(reclaimed.parse(options));
    TerrainParameters parameters;
    parameters.verticalExaggeration = 5;
    QElapsedTimer timer;
    timer.start();
    CoastalTerrain terrain(parameters, {base, built, lakes});
    const auto meshes = terrain.generateMeshes();
    const qint64 clippingMilliseconds = timer.elapsed();
    if (!meshes.land || !meshes.sea || !meshes.inlandWater)
        return false;
    timer.restart();
    const auto seaGrid = terrain.generateSeaWaveMesh();
    const auto renderedSea = buildOceanFftMesh(seaGrid, nullptr);
    if (!renderedSea)
        return false;
    double seaArea = 0, poorArea = 0, oversizedArea = 0;
    const double maxEdge =
        std::max(terrain.parameters().mapBounds.width(), terrain.parameters().mapBounds.height()) / 128.0;
    std::size_t movable = 0;
    for (const auto& uv : renderedSea->textureCoordinates())
        movable += uv.y() > 0;
    for (size_t i = 0; i < renderedSea->indices().size(); i += 3)
    {
        const auto& a = renderedSea->vertices()[renderedSea->indices()[i]].position;
        const auto& b = renderedSea->vertices()[renderedSea->indices()[i + 1]].position;
        const auto& c = renderedSea->vertices()[renderedSea->indices()[i + 2]].position;
        const double cross = std::abs((double(b.x()) - a.x()) * (double(c.z()) - a.z())
                                      - (double(b.z()) - a.z()) * (double(c.x()) - a.x()));
        const double lengths = (a - b).lengthSquared() + (b - c).lengthSquared() + (c - a).lengthSquared();
        seaArea += cross;
        if (lengths > 0 && 2 * std::sqrt(3.0) * cross / lengths < 0.05)
            poorArea += cross;
        if (std::max({(a - b).length(), (b - c).length(), (c - a).length()}) > maxEdge)
            oversizedArea += cross;
    }
    qInfo() << "Rendered sea vertices" << renderedSea->vertices().size() << "triangles"
            << renderedSea->indices().size() / 3 << "movable vertices" << movable << "poor-triangle area fraction"
            << poorArea / seaArea << "oversized-triangle area fraction" << oversizedArea / seaArea << "ms"
            << timer.elapsed();
    if (poorArea / seaArea >= 0.02 || oversizedArea / seaArea >= 0.001
        || std::abs(area(*renderedSea) - area(*meshes.sea)) / area(*meshes.sea) >= 0.00001 || movable == 0)
    {
        qCritical() << "Real-map ocean waves need a local, nondegenerate grid that preserves the sea footprint";
        return false;
    }
    const auto seaBounds = terrain.parameters().mapBounds;
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x)
        {
            const QPointF point(seaBounds.left() + (x + 0.37) * seaBounds.width() / 8,
                                seaBounds.top() + (y + 0.41) * seaBounds.height() / 8);
            const bool hit = bool(renderedSea->intersectRay({float(point.x()), 10, -float(point.y())}, {0, -1, 0}, 20));
            if (hit != terrain.seaFootprint().contains(point))
            {
                qCritical() << "The gridded sea must match the real shoreline at" << point;
                return false;
            }
        }
    if (!testLandNormals(*meshes.land, terrain.parameters()))
        return false;
    if (!testCellSeams(*meshes.land))
        return false;
    options.useWgs84BuildTransform = false;
    struct RoadLayer
    {
        const char* path;
        float width;
    };
    for (const RoadLayer layer :
         {RoadLayer{"./sgMap/singapore.osm-mainroads", 8}, RoadLayer{"./sgMap/singapore.osm-minorroads", 5},
          RoadLayer{"./sgMap/singapore.osm-motorways", 14}, RoadLayer{"./sgMap/singapore.osm-aeroways", 14}})
    {
        ShapefileLayerParser parser(layer.path);
        const auto roadSource = parser.parse(options);
        timer.restart();
        const auto roadMesh = generateTerrainRoads(roadSource, meshes, layer.width);
        const qint64 roadMilliseconds = timer.elapsed();
        if (!roadMesh.mesh || roadSource.vertices.empty())
        {
            qCritical() << "The bundled road layer must produce a draped mesh:" << layer.path;
            return false;
        }
        qInfo() << layer.path << "draping ms" << roadMilliseconds << "source vertices" << roadSource.vertices.size()
                << "mesh vertices" << roadMesh.mesh->vertices().size() << "triangles"
                << roadMesh.mesh->indices().size() / 3 << "uncovered pieces" << roadMesh.skippedSegments;
    }
    const double total = area(*meshes.land) + area(*meshes.sea) + area(*meshes.inlandWater);
    const auto bounds = terrain.parameters().mapBounds;
    const double expected = bounds.width() * bounds.height();
    size_t largest = 0;
    double largestArea = 0;
    for (size_t i = 0; i < meshes.land->indices().size(); i += 3)
    {
        const auto& a = meshes.land->vertices()[meshes.land->indices()[i]].position;
        const auto& b = meshes.land->vertices()[meshes.land->indices()[i + 1]].position;
        const auto& c = meshes.land->vertices()[meshes.land->indices()[i + 2]].position;
        const double projected = std::abs((double(b.x()) - a.x()) * (double(c.z()) - a.z())
                                          - (double(b.z()) - a.z()) * (double(c.x()) - a.x()));
        if (projected > largestArea)
        {
            largestArea = projected;
            largest = i;
        }
    }
    const auto& a = meshes.land->vertices()[meshes.land->indices()[largest]].position;
    const auto& b = meshes.land->vertices()[meshes.land->indices()[largest + 1]].position;
    const auto& c = meshes.land->vertices()[meshes.land->indices()[largest + 2]].position;
    const auto centroid = (a + b + c) / 3;
    QElapsedTimer pickingTimer;
    pickingTimer.start();
    const auto picked = meshes.land->intersectRay({centroid.x(), 10000, centroid.z()}, {0, -1, 0}, 20000);
    const double pickingMilliseconds = pickingTimer.nsecsElapsed() / 1000000.0;
    if (!picked || (picked->position - centroid).length() > 0.1)
    {
        qCritical() << "Real-map picking must intersect the rendered indexed mesh";
        return false;
    }
    qInfo() << "Indexed real-map ray picking ms" << pickingMilliseconds;
    qInfo() << "Map clipping ms" << clippingMilliseconds << "land vertices" << meshes.land->vertices().size()
            << "land triangles" << meshes.land->indices().size() / 3 << "lake regions" << terrain.lakes().size()
            << "discarded zero-area water fragments" << terrain.discardedWaterFragments() << "relative coverage error"
            << std::abs(total - expected) / expected;
    double lakePathArea = 0;
    for (const auto& lake : terrain.lakes())
        lakePathArea += pathArea(lake.footprint);
    qInfo() << "Land mesh/path area" << area(*meshes.land) << pathArea(terrain.landFootprint()) << "sea mesh/path area"
            << area(*meshes.sea) << pathArea(terrain.seaFootprint()) << "lake mesh/path area"
            << area(*meshes.inlandWater) << lakePathArea << "domain" << expected;
    QPainterPath lakePath;
    for (const auto& lake : terrain.lakes())
        lakePath.addPath(lake.footprint);
    int gaps = 0, overlaps = 0;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x)
        {
            const QPointF point(bounds.left() + (x + 0.5) * bounds.width() / 32,
                                bounds.top() + (y + 0.5) * bounds.height() / 32);
            const int coverage = terrain.landFootprint().contains(point) + terrain.seaFootprint().contains(point)
                                 + lakePath.contains(point);
            gaps += coverage == 0;
            overlaps += coverage > 1;
        }
    qInfo() << "Path partition samples gaps/overlaps" << gaps << overlaps << "fill rules"
            << terrain.landFootprint().fillRule() << terrain.seaFootprint().fillRule();
    return std::abs(total - expected) / expected < 0.00001 && gaps == 0 && overlaps == 0
           && std::abs(area(*meshes.land) - pathArea(terrain.landFootprint())) / expected < 0.00001;
}
#endif
}  // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    if (!testCoverage() || !testCoastalLakeLevel() || !testLandOverlayClipping() || !testLandBoard()
        || !testOceanMesh())
        return 1;
#ifdef COASTAL_MAP_TEST
    if (app.arguments().contains(QStringLiteral("--map")) && !testMap())
        return 2;
#endif
    return 0;
}
