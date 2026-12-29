#include <QCoreApplication>
#include <QDebug>
#include <QElapsedTimer>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

#include "SyntheticTerrain.h"
#include "geoTransform.h"

namespace
{
template <class Exception, class Action>
bool rejects(Action action, const char* message)
{
    try
    {
        action();
    }
    catch (const Exception&)
    {
        return true;
    }
    qCritical() << message;
    return false;
}

bool testHeightField()
{
    TerrainParameters parameters;
    parameters.mapBounds = QRectF(-16000, -12000, 32000, 24000);
    SyntheticTerrain terrain(parameters);
    SyntheticTerrain repeated(parameters);
    parameters.seed = 42;
    SyntheticTerrain otherSeed(parameters);
    parameters.seed = 1;
    parameters.verticalExaggeration = 5;
    SyntheticTerrain exaggerated(parameters);
    auto detailedParameters = terrain.parameters();
    detailedParameters.columns = detailedParameters.rows = 257;
    SyntheticTerrain detailed(detailedParameters);
    float minimum = parameters.maximumElevationMetres;
    float maximum = 0;
    bool different = false;
    for (int y = 0; y <= 24; ++y)
        for (int x = 0; x <= 32; ++x)
        {
            const double mapX = -16000 + x * 1000;
            const double mapY = -12000 + y * 1000;
            const float height = terrain.elevationAt(mapX, mapY);
            if (!std::isfinite(height) || height < 0 || height > 150 || height != repeated.elevationAt(mapX, mapY)
                || height != exaggerated.elevationAt(mapX, mapY) || height != detailed.elevationAt(mapX, mapY)
                || exaggerated.worldPositionAt(mapX, mapY).y() != height * 5)
            {
                qCritical() << "Height samples must be bounded, repeatable and independent of exaggeration";
                return false;
            }
            minimum = std::min(minimum, height);
            maximum = std::max(maximum, height);
            different |= std::abs(height - otherSeed.elevationAt(mapX, mapY)) > 1;
        }
#ifdef HMIIOS_DISABLE_RANDOM_TERRAIN
    if (different || minimum != 0 || maximum != 0)
    {
        qCritical() << "Disabled random terrain must remain flat for all seeds";
        return false;
    }
#else
    if (!different || maximum - minimum < 50 || maximum < 100)
    {
        qCritical() << "Synthetic terrain must contain broad relief and respond to its seed";
        return false;
    }
#endif
    for (int frequency : {3, 7, 15})
    {
        const double boundary = -16000.0 + 32000.0 / frequency;
        if (std::abs(terrain.elevationAt(boundary - 0.01, 800) - terrain.elevationAt(boundary + 0.01, 800)) > 0.01)
        {
            qCritical() << "The height field must remain continuous across internal noise cell boundaries";
            return false;
        }
        const double center = terrain.elevationAt(boundary, 800);
        const double leftSlope = center - terrain.elevationAt(boundary - 1, 800);
        const double rightSlope = terrain.elevationAt(boundary + 1, 800) - center;
        if (std::abs(leftSlope - rightSlope) > 0.0001)
        {
            qCritical() << "Height-field slopes must not form seams at noise cell boundaries";
            return false;
        }
    }
    MapProperty property;
    property.centerX = 103.8481f;
    property.centerY = static_cast<float>(WGS84_TO_WGS84WEBMERCATOR(1.35));
    const double latitude = WGS84WEBMERCATOR_TO_WGS84(property.centerY);
    const double east = X_WGS84_BUILD_COORD_TO_MAP_COORD(property.centerX + 0.01, property);
    const double north = Y_WGS84_BUILD_COORD_TO_MAP_COORD(latitude + 0.01, property);
    const QVector3D world = exaggerated.worldPositionAt(east, north);
    if (SyntheticTerrain::mapPosition(world) != QPointF(east, north) || world.x() != east || world.z() != -north
        || world.y() != terrain.elevationAt(east, north) * 5 || terrain.worldPositionAt(0, 0).x() != 0
        || terrain.worldPositionAt(0, 0).z() != 0)
    {
        qCritical() << "World coordinates must preserve the existing local metre origin and north/east axes";
        return false;
    }
    for (int row : {0, 64, 128})
        for (int column : {0, 64, 128})
        {
            const double x = -16000 + column * 250;
            const double y = -12000 + row * 187.5;
            if (terrain.gridWorldPosition(column, row) != terrain.worldPositionAt(x, y)
                || terrain.gridWorldPosition(column, row) != detailed.gridWorldPosition(column * 2, row * 2))
            {
                qCritical() << "Grid sampling must share the same height and coordinate definition";
                return false;
            }
        }
    parameters.maximumElevationMetres = 0;
    SyntheticTerrain flat(parameters);
    return flat.elevationAt(1200, 500) == 0 && flat.worldPositionAt(1200, 500).y() == 0;
}

bool testInvalidParameters()
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const float infinity = std::numeric_limits<float>::infinity();
    for (QRectF bounds : {QRectF(0, 0, 0, 10), QRectF(0, 0, 10, -1), QRectF(nan, 0, 10, 10), QRectF(0, 0, infinity, 10),
                          QRectF(1e100, 0, 1e100, 10),
                          QRectF(-std::numeric_limits<float>::max(), 0, 2.0 * std::numeric_limits<float>::max(), 10)})
    {
        TerrainParameters parameters;
        parameters.mapBounds = bounds;
        if (!rejects<std::invalid_argument>([&] { SyntheticTerrain invalid(parameters); }, "Invalid bounds accepted"))
            return false;
    }
    TerrainParameters parameters;
    parameters.columns = 1;
    if (!rejects<std::invalid_argument>([&] { SyntheticTerrain invalid(parameters); },
                                        "Invalid grid dimensions accepted"))
        return false;
    parameters.columns = parameters.rows = 65537;
    if (!rejects<std::invalid_argument>([&] { SyntheticTerrain invalid(parameters); },
                                        "Overflowing grid dimensions accepted"))
        return false;
    parameters.columns = 2;
    parameters.rows = std::numeric_limits<int>::max();
    if (!rejects<std::invalid_argument>([&] { SyntheticTerrain invalid(parameters); },
                                        "Overflowing triangle count accepted"))
        return false;
    parameters = {};
    parameters.mapBounds = QRectF(1000000, 0, 1, 10);
    if (!rejects<std::invalid_argument>([&] { SyntheticTerrain invalid(parameters); },
                                        "Collapsed float grid spacing accepted"))
        return false;
    parameters.mapBounds = QRectF(999999.96875, 0, 8, 10);
    if (!rejects<std::invalid_argument>([&] { SyntheticTerrain invalid(parameters); },
                                        "Collapsing midpoint ties accepted"))
        return false;
    parameters = {};
    parameters.verticalExaggeration = 0;
    if (!rejects<std::invalid_argument>([&] { SyntheticTerrain invalid(parameters); }, "Zero exaggeration accepted"))
        return false;
    parameters.verticalExaggeration = infinity;
    if (!rejects<std::invalid_argument>([&] { SyntheticTerrain invalid(parameters); },
                                        "Infinite exaggeration accepted"))
        return false;
    parameters.verticalExaggeration = std::numeric_limits<float>::max();
    if (!rejects<std::invalid_argument>([&] { SyntheticTerrain invalid(parameters); }, "Height overflow accepted"))
        return false;
    parameters = {};
    parameters.maximumElevationMetres = -1;
    if (!rejects<std::invalid_argument>([&] { SyntheticTerrain invalid(parameters); },
                                        "Negative elevation limit accepted"))
        return false;
    SyntheticTerrain terrain;
    return rejects<std::invalid_argument>([&] { terrain.elevationAt(nan, 0); }, "Non-finite map sample accepted")
           && rejects<std::out_of_range>([&] { terrain.elevationAt(25001, 0); }, "Outside map sample accepted")
           && rejects<std::out_of_range>([&] { terrain.gridWorldPosition(-1, 0); }, "Negative grid index accepted")
           && rejects<std::out_of_range>([&] { terrain.gridWorldPosition(129, 0); }, "Outside grid index accepted")
           && rejects<std::invalid_argument>([&] { SyntheticTerrain::mapPosition(QVector3D(0, infinity, 0)); },
                                             "Non-finite world sample accepted");
}

bool testMeshData()
{
    const std::vector<TerrainVertex> vertices{
        {QVector3D(-4, 10, -3), QVector3D(0, 1, 0)},
        {QVector3D(2, 15, -3), QVector3D(0, 1, 0)},
        {QVector3D(-4, 12, 8), QVector3D(0, 1, 0)},
    };
    TerrainMesh mesh(vertices, {0, 2, 1});
    TerrainMesh textured(vertices, {0, 2, 1}, {QVector2D(0, 0), QVector2D(1, 0), QVector2D(0, 1)});
    auto withUnusedVertex = vertices;
    withUnusedVertex.push_back({QVector3D(10000, 100000, -10000), QVector3D(0, 1, 0)});
    TerrainMesh indexedBounds(withUnusedVertex, {0, 2, 1});
    if (mesh.boundsMinimum() != QVector3D(-4, 10, -3) || mesh.boundsMaximum() != QVector3D(2, 15, 8)
        || !mesh.textureCoordinates().empty() || textured.boundsMinimum() != mesh.boundsMinimum()
        || indexedBounds.boundsMinimum() != mesh.boundsMinimum()
        || indexedBounds.boundsMaximum() != mesh.boundsMaximum())
    {
        qCritical() << "Bounds must cover indexed world vertices with optional texture coordinates";
        return false;
    }
    auto invalidVertices = vertices;
    invalidVertices.front().position.setX(std::numeric_limits<float>::quiet_NaN());
    if (!rejects<std::invalid_argument>([&] { TerrainMesh invalid(invalidVertices, {0, 2, 1}); },
                                        "Non-finite mesh position accepted"))
        return false;
    invalidVertices = vertices;
    invalidVertices.front().normal = QVector3D();
    auto excessiveBounds = vertices;
    excessiveBounds[0].position.setX(-std::numeric_limits<float>::max());
    excessiveBounds[1].position.setX(std::numeric_limits<float>::max());
    auto collinear = vertices;
    collinear[2].position = (collinear[0].position + collinear[1].position) / 2;
    return rejects<std::invalid_argument>([&] { TerrainMesh invalid({}, {}); }, "Empty mesh accepted")
           && rejects<std::invalid_argument>([&] { TerrainMesh invalid(vertices, {0, 1}); },
                                             "Incomplete triangle accepted")
           && rejects<std::out_of_range>([&] { TerrainMesh invalid(vertices, {0, 1, 3}); },
                                         "Outside vertex index accepted")
           && rejects<std::invalid_argument>([&] { TerrainMesh invalid(vertices, {0, 0, 1}); },
                                             "Repeated triangle index accepted")
           && rejects<std::invalid_argument>([&] { TerrainMesh invalid(collinear, {0, 2, 1}); },
                                             "Collinear triangle accepted")
           && rejects<std::invalid_argument>([&] { TerrainMesh invalid(excessiveBounds, {0, 2, 1}); },
                                             "Float-overflowing mesh bounds accepted")
           && rejects<std::invalid_argument>([&] { TerrainMesh invalid(invalidVertices, {0, 2, 1}); },
                                             "Zero normal accepted")
           && rejects<std::invalid_argument>([&] { TerrainMesh invalid(vertices, {0, 2, 1}, {QVector2D()}); },
                                             "Mismatched texture coordinates accepted")
           && rejects<std::invalid_argument>(
               [&] {
                   TerrainMesh invalid(
                       vertices, {0, 2, 1},
                       {QVector2D(std::numeric_limits<float>::infinity(), 0), QVector2D(), QVector2D()});
               },
               "Non-finite texture coordinates accepted");
}

bool testGeneratedMesh()
{
    TerrainParameters parameters;
    parameters.verticalExaggeration = 5;
    const SyntheticTerrain terrain(parameters);
    const TerrainMesh mesh = terrain.generateMesh();
    if (mesh.vertices().size() != 16641 || mesh.indices().size() != 98304
        || mesh.textureCoordinates().size() != mesh.vertices().size())
    {
        qCritical() << "The initial grid must contain 16641 vertices and 32768 indexed triangles";
        return false;
    }
    for (int row = 0; row < parameters.rows; ++row)
        for (int column = 0; column < parameters.columns; ++column)
        {
            const size_t index = static_cast<size_t>(row) * parameters.columns + column;
            const auto& vertex = mesh.vertices()[index];
            if (vertex.position != terrain.gridWorldPosition(column, row) || vertex.normal.y() <= 0
                || std::abs(vertex.normal.lengthSquared() - 1) > 0.00001
                || mesh.textureCoordinates()[index] != QVector2D(column / 128.0f, row / 128.0f))
            {
                qCritical()
                    << "Generated interior/edge vertices must use canonical heights, unit upward normals and UVs";
                return false;
            }
        }
    std::vector<bool> referenced(mesh.vertices().size());
    for (size_t i = 0; i < mesh.indices().size(); i += 3)
    {
        for (size_t corner = 0; corner < 3; ++corner)
            referenced[mesh.indices()[i + corner]] = true;
        const auto& a = mesh.vertices()[mesh.indices()[i]].position;
        const auto& b = mesh.vertices()[mesh.indices()[i + 1]].position;
        const auto& c = mesh.vertices()[mesh.indices()[i + 2]].position;
        if (QVector3D::crossProduct(b - a, c - a).y() <= 0)
        {
            qCritical() << "Every triangle must face upward with counter-clockwise winding";
            return false;
        }
    }
    if (std::find(referenced.begin(), referenced.end(), false) != referenced.end())
    {
        qCritical() << "All interior and boundary grid vertices must participate in indexed triangles";
        return false;
    }
    const size_t center = 64 * 129 + 64;
    const auto& left = mesh.vertices()[center - 1].position;
    const auto& right = mesh.vertices()[center + 1].position;
    const auto& south = mesh.vertices()[center - 129].position;
    const auto& north = mesh.vertices()[center + 129].position;
    const QVector3D expected = QVector3D::crossProduct(right - left, north - south).normalized();
    if ((mesh.vertices()[center].normal - expected).length() > 0.00001)
    {
        qCritical() << "Normals must reflect exaggerated world heights, not nominal heights";
        return false;
    }
    for (size_t corner : {size_t(0), mesh.vertices().size() - 1})
    {
        const size_t west = corner == 0 ? corner : corner - 1;
        const size_t east = corner == 0 ? corner + 1 : corner;
        const size_t southIndex = corner == 0 ? corner : corner - 129;
        const size_t northIndex = corner == 0 ? corner + 129 : corner;
        const auto expectedEdge =
            QVector3D::crossProduct(mesh.vertices()[east].position - mesh.vertices()[west].position,
                                    mesh.vertices()[northIndex].position - mesh.vertices()[southIndex].position)
                .normalized();
        if ((mesh.vertices()[corner].normal - expectedEdge).length() > 0.00001)
        {
            qCritical() << "Boundary normals must use one-sided world-space differences";
            return false;
        }
    }
    parameters.columns = 3;
    parameters.rows = 2;
    parameters.maximumElevationMetres = 0;
    const TerrainMesh flat = SyntheticTerrain(parameters).generateMesh();
    if (flat.vertices().size() != 6 || flat.indices().size() != 12 || flat.boundsMinimum().y() != 0
        || flat.boundsMaximum().y() != 0)
        return false;
    for (const auto& vertex : flat.vertices())
        if (vertex.normal != QVector3D(0, 1, 0))
            return false;
    return true;
}

void benchmarkMeshes()
{
    for (int resolution : {129, 257})
    {
        TerrainParameters parameters;
        parameters.columns = parameters.rows = resolution;
        parameters.verticalExaggeration = 5;
        SyntheticTerrain terrain(parameters);
        std::vector<double> times;
        for (int iteration = 0; iteration < 5; ++iteration)
        {
            QElapsedTimer timer;
            timer.start();
            const auto mesh = terrain.generateMesh();
            times.push_back(timer.nsecsElapsed() / 1000000.0);
            if (iteration == 4)
            {
                std::sort(times.begin(), times.end());
                qInfo() << resolution << "grid: vertices" << mesh.vertices().size() << "triangles"
                        << mesh.indices().size() / 3 << "raw bytes"
                        << mesh.vertices().size() * 32 + mesh.indices().size() * 4 << "median CPU generation ms"
                        << times[2];
            }
        }
    }
}
}  // namespace

static bool testRayPicking()
{
    const QVector3D up(0, 1, 0);
    for (const float offset : {0.0f, 100000.0f})
    {
        const TerrainMesh mesh({{{offset, 0, offset}, up},
                                {{offset + 4, 4, offset}, up},
                                {{offset, 0, offset - 4}, up},
                                {{offset, -10, offset}, up},
                                {{offset + 4, -10, offset}, up},
                                {{offset, -10, offset - 4}, up}},
                               {3, 4, 5, 0, 1, 2});
        const auto hit = mesh.intersectRay({offset + 1, 20, offset - 1}, {0, -5, 0}, 100);
        const auto edge = mesh.intersectRay({offset + 2, 20, offset - 2}, {0, -1, 0}, 100);
        if (!hit || hit->triangle != 1 || hit->position != QVector3D(offset + 1, 1, offset - 1)
            || std::abs(hit->distance - 19) > 1e-8 || !edge || edge->position.y() != 2
            || mesh.intersectRay({offset + 3, 20, offset - 3}, {0, -1, 0}, 100)
            || mesh.intersectRay({offset + 1, -20, offset - 1}, {0, 1, 0}, 100)
            || mesh.intersectRay({offset + 1, 20, offset - 1}, {0, -1, 0}, 18)
            || mesh.intersectRay({offset + 1, 1, offset - 1}, {1, 1, 0}, 100))
        {
            qCritical() << "Ray picking must select the nearest visible triangle, not its bounds or height sampler";
            return false;
        }
        if (!rejects<std::invalid_argument>([&] { mesh.intersectRay({}, {}, 100); }, "Zero picking ray accepted")
            || !rejects<std::invalid_argument>(
                [&] { mesh.intersectRay({std::numeric_limits<float>::quiet_NaN(), 0, 0}, {0, -1, 0}, 100); },
                "Nonfinite picking ray accepted")
            || !rejects<std::invalid_argument>([&] { mesh.intersectRay({}, {0, -1, 0}, 0); },
                                               "Invalid picking distance accepted"))
            return false;
    }
    return true;
}

int main(int argc, char* argv[])
{
    QCoreApplication application(argc, argv);
    if (!testHeightField() || !testInvalidParameters() || !testMeshData() || !testGeneratedMesh() || !testRayPicking())
    {
        qCritical() << "Synthetic terrain tests failed";
        return 1;
    }
    if (application.arguments().contains(QStringLiteral("--mesh-benchmark")))
        benchmarkMeshes();
    return 0;
}
