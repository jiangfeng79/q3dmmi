#include "CoastalTerrain.h"
#include "TerrainRoads.h"
#include "polygonTessellator.h"

#include <QCoreApplication>
#include <QDebug>
#include <QElapsedTimer>

#ifdef COASTAL_MAP_TEST
#include "layerParser.h"
#endif

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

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
        sum += std::abs((double(b.x) - a.x) * (double(c.y) - a.y)
                     - (double(b.y) - a.y) * (double(c.x) - a.x)) / 2;
    }
    return sum;
}

bool testLandNormals(const TerrainMesh& mesh, const TerrainParameters& parameters)
{
    const double maximumHeight = double(parameters.maximumElevationMetres) * parameters.verticalExaggeration;
    const double minimumNormalY = 1 / std::hypot(maximumHeight * (parameters.columns - 1) / parameters.mapBounds.width(),
        1.0, maximumHeight * (parameters.rows - 1) / parameters.mapBounds.height());
    for (const auto& vertex : mesh.vertices())
    {
        if (vertex.normal.y() < minimumNormalY - 0.00001)
        {
            qCritical() << "Land shading must not amplify slopes below the mesh resolution"
                        << vertex.position << vertex.normal << minimumNormalY;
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
    struct Edge { double first, last, firstHeight, lastHeight; };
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
                        return std::lerp(edge.firstHeight, edge.lastHeight, (coordinate - edge.first) / (edge.last - edge.first));
                    };
                    if (std::abs(height(edges[i]) - height(edges[j])) > 0.01)
                    {
                        qCritical() << "Adjacent terrain cell edges must meet without vertical cracks"
                                    << line.first << line.second << coordinate << height(edges[i]) << height(edges[j]);
                        return false;
                    }
                }
            }
    }
    return true;
}

bool testCoastalLakeLevel()
{
    const TerrainContours contours{
        polygons({{{0,0,0},{4000,0,0},{4000,4000,0},{0,4000,0}}}),
        polygons({}),
        polygons({{{10,1000,0},{20,1000,0},{20,1500,0},{10,1500,0}}})};
    CoastalTerrain terrain(TerrainParameters{}, contours);
    if (terrain.lakes().size() != 1 || terrain.lakes()[0].elevation > 0.02
        || terrain.elevationAt(10, 1200) != terrain.lakes()[0].elevation)
    {
        qCritical() << "Coastal water levels must follow the sea taper instead of creating artificial cliffs";
        return false;
    }
    return true;
}

bool testCoverage()
{
    const TerrainContours contours{
        polygons({{{0,0,0},{4000,0,0},{4000,4000,0},{0,4000,0}},
                  {{500,500,0},{1500,500,0},{1500,1500,0},{500,1500,0}},
                  {{4500,0,0},{4520,0,0},{4520,20,0},{4500,20,0}}}),
        polygons({}),
        polygons({{{2000,2000,0},{3000,2000,0},{3000,3000,0},{2000,3000,0}},
                  {{2400,2400,0},{2600,2400,0},{2600,2600,0},{2400,2600,0}}})};
    TerrainParameters parameters;
    parameters.columns = parameters.rows = 17;
    parameters.verticalExaggeration = 5;
    CoastalTerrain terrain(parameters, contours);
    const auto meshes = terrain.generateMeshes();
    const double expectedLand = 4000.0 * 4000 - 1000.0 * 1000 - 1000.0 * 1000 + 200.0 * 200 + 20.0 * 20;
    const double expectedWater = 1000.0 * 1000 - 200.0 * 200;
    if (!meshes.land || !meshes.sea || !meshes.inlandWater
        || std::abs(area(*meshes.land) - expectedLand) > 2
        || std::abs(area(*meshes.inlandWater) - expectedWater) > 2
        || std::abs(area(*meshes.land) + area(*meshes.sea) + area(*meshes.inlandWater)
                    - terrain.parameters().mapBounds.width() * terrain.parameters().mapBounds.height()) > 5)
    {
        qCritical() << "Clipped cells must preserve islands, coastal holes and lake islands without coverage gaps";
        return false;
    }
    if (!testLandNormals(*meshes.land, terrain.parameters()))
        return false;
    if (!testCellSeams(*meshes.land))
        return false;
    if (terrain.lakes().size() != 1 || terrain.lakes()[0].elevation <= 0
        || terrain.elevationAt(0, 2000) != 0
        || terrain.elevationAt(1000, 1000) != 0
        || terrain.elevationAt(2100, 2100) != terrain.lakes()[0].elevation
        || std::abs(terrain.elevationAt(2000, 2500) - terrain.lakes()[0].elevation) > 0.0001
        || std::abs(terrain.elevationAt(2000.01, 2500) - terrain.lakes()[0].elevation) > 0.01)
    {
        qCritical() << "Sea shores must taper to zero and lake shores to their local water elevation";
        return false;
    }
    for (const auto& vertex : meshes.inlandWater->vertices())
        if (vertex.position.y() != terrain.lakes()[0].elevation * 5 || vertex.normal != QVector3D(0,1,0))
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
    roads.vertices = {{500,1800,999}, {3500,1800,999}};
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
        const auto hit = meshes.land->intersectRay(vertex.position + QVector3D(0, 1000, 0), {0,-1,0}, 2000);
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
    catch (const std::invalid_argument&) {}
    try
    {
        generateTerrainRoads(roads, meshes, 0);
        qCritical() << "Invalid road widths must be rejected";
        return false;
    }
    catch (const std::invalid_argument&) {}
    try
    {
        CoastalTerrain invalid(parameters, {});
        qCritical() << "Missing contour snapshots must be rejected";
        return false;
    }
    catch (const std::invalid_argument&) {}
    try
    {
        terrain.elevationAt(std::numeric_limits<double>::quiet_NaN(), 0);
        qCritical() << "Invalid sampling coordinates must be rejected before spatial indexing";
        return false;
    }
    catch (const std::invalid_argument&) {}
    auto malformed = std::make_shared<LayerGeometry>(*contours.coast);
    malformed->rings.front() = 1;
    try
    {
        CoastalTerrain invalid(parameters, {malformed, contours.reclaimed, contours.water});
        qCritical() << "Contour rings must start at the first vertex";
        return false;
    }
    catch (const std::invalid_argument&) {}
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
    CoastalTerrain terrain(parameters, {base,built,lakes});
    const auto meshes = terrain.generateMeshes();
    const qint64 clippingMilliseconds = timer.elapsed();
    if (!meshes.land || !meshes.sea || !meshes.inlandWater)
        return false;
    if (!testLandNormals(*meshes.land, terrain.parameters()))
        return false;
    if (!testCellSeams(*meshes.land))
        return false;
    options.useWgs84BuildTransform = false;
    struct RoadLayer { const char* path; float width; };
    for (const RoadLayer layer : {RoadLayer{"./sgMap/singapore.osm-mainroads", 8},
                                  RoadLayer{"./sgMap/singapore.osm-minorroads", 5},
                                  RoadLayer{"./sgMap/singapore.osm-motorways", 14},
                                  RoadLayer{"./sgMap/singapore.osm-aeroways", 14}})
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
                << "mesh vertices" << roadMesh.mesh->vertices().size() << "triangles" << roadMesh.mesh->indices().size() / 3
                << "uncovered pieces" << roadMesh.skippedSegments;
    }
    const double total = area(*meshes.land) + area(*meshes.sea) + area(*meshes.inlandWater);
    const auto bounds = terrain.parameters().mapBounds;
    const double expected = bounds.width() * bounds.height();
    size_t largest = 0;
    double largestArea = 0;
    for (size_t i = 0; i < meshes.land->indices().size(); i += 3)
    {
        const auto& a = meshes.land->vertices()[meshes.land->indices()[i]].position;
        const auto& b = meshes.land->vertices()[meshes.land->indices()[i+1]].position;
        const auto& c = meshes.land->vertices()[meshes.land->indices()[i+2]].position;
        const double projected = std::abs((double(b.x())-a.x()) * (double(c.z())-a.z())
                                       - (double(b.z())-a.z()) * (double(c.x())-a.x()));
        if (projected > largestArea)
        {
            largestArea = projected;
            largest = i;
        }
    }
    const auto& a = meshes.land->vertices()[meshes.land->indices()[largest]].position;
    const auto& b = meshes.land->vertices()[meshes.land->indices()[largest+1]].position;
    const auto& c = meshes.land->vertices()[meshes.land->indices()[largest+2]].position;
    const auto centroid = (a + b + c) / 3;
    QElapsedTimer pickingTimer;
    pickingTimer.start();
    const auto picked = meshes.land->intersectRay({centroid.x(),10000,centroid.z()}, {0,-1,0}, 20000);
    const double pickingMilliseconds = pickingTimer.nsecsElapsed() / 1000000.0;
    if (!picked || (picked->position - centroid).length() > 0.1)
    {
        qCritical() << "Real-map picking must intersect the rendered indexed mesh";
        return false;
    }
    qInfo() << "Indexed real-map ray picking ms" << pickingMilliseconds;
    qInfo() << "Map clipping ms" << clippingMilliseconds << "land vertices" << meshes.land->vertices().size()
            << "land triangles" << meshes.land->indices().size()/3 << "lake regions" << terrain.lakes().size()
            << "discarded zero-area water fragments" << terrain.discardedWaterFragments()
            << "relative coverage error" << std::abs(total-expected)/expected;
    double lakePathArea = 0;
    for (const auto& lake : terrain.lakes())
        lakePathArea += pathArea(lake.footprint);
    qInfo() << "Land mesh/path area" << area(*meshes.land) << pathArea(terrain.landFootprint())
            << "sea mesh/path area" << area(*meshes.sea) << pathArea(terrain.seaFootprint())
            << "lake mesh/path area" << area(*meshes.inlandWater) << lakePathArea << "domain" << expected;
    QPainterPath lakePath;
    for (const auto& lake : terrain.lakes())
        lakePath.addPath(lake.footprint);
    int gaps = 0, overlaps = 0;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x)
        {
            const QPointF point(bounds.left() + (x + 0.5) * bounds.width() / 32,
                                bounds.top() + (y + 0.5) * bounds.height() / 32);
            const int coverage = terrain.landFootprint().contains(point)
                + terrain.seaFootprint().contains(point) + lakePath.contains(point);
            gaps += coverage == 0;
            overlaps += coverage > 1;
        }
    qInfo() << "Path partition samples gaps/overlaps" << gaps << overlaps
            << "fill rules" << terrain.landFootprint().fillRule() << terrain.seaFootprint().fillRule();
    return std::abs(total-expected)/expected < 0.00001 && gaps == 0 && overlaps == 0
        && std::abs(area(*meshes.land) - pathArea(terrain.landFootprint())) / expected < 0.00001;
}
#endif
}

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    if (!testCoverage() || !testCoastalLakeLevel())
        return 1;
#ifdef COASTAL_MAP_TEST
    if (app.arguments().contains(QStringLiteral("--map")) && !testMap())
        return 2;
#endif
    return 0;
}
