#include "TerrainGeometry.h"

#include <QDebug>
#include <QPromise>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <new>
#include <stdexcept>

#include "TerrainRoads.h"
#include "geoTransform.h"
#include "ocean_fft/OceanFftMesh.h"

namespace
{
void configureTerrainGeometry(QQuick3DGeometry& geometry)
{
    using Attribute = QQuick3DGeometry::Attribute;
    geometry.setStride(8 * sizeof(float));
    geometry.setPrimitiveType(QQuick3DGeometry::PrimitiveType::Triangles);
    geometry.addAttribute(Attribute::PositionSemantic, 0, Attribute::F32Type);
    geometry.addAttribute(Attribute::NormalSemantic, 3 * sizeof(float), Attribute::F32Type);
    geometry.addAttribute(Attribute::TexCoordSemantic, 6 * sizeof(float), Attribute::F32Type);
    geometry.addAttribute(Attribute::IndexSemantic, 0, Attribute::U32Type);
}
}  // namespace

TerrainGeometry::TerrainGeometry(QQuick3DObject* parent)
    : QQuick3DGeometry(parent),
      m_seaGeometry(new QQuick3DGeometry(this)),
      m_inlandWaterGeometry(new QQuick3DGeometry(this)),
      m_seaWireGeometry(new QQuick3DGeometry(this)),
      m_inlandWaterWireGeometry(new QQuick3DGeometry(this)),
      m_landEdgeGeometry(new QQuick3DGeometry(this)),
      m_landPatches(this),
      m_buildings(this)
{
    m_parameters.verticalExaggeration = 5;
    m_parameters.maximumElevationMetres = 0;
    for (auto* geometry :
         std::array<QQuick3DGeometry*, 6>{this, m_seaGeometry, m_inlandWaterGeometry, m_seaWireGeometry,
                                          m_inlandWaterWireGeometry, m_landEdgeGeometry})
    {
        configureTerrainGeometry(*geometry);
    }
    m_seaWireGeometry->setPrimitiveType(PrimitiveType::Lines);
    m_inlandWaterWireGeometry->setPrimitiveType(PrimitiveType::Lines);
    connect(&m_watcher, &QFutureWatcher<TerrainGenerationResult>::resultReadyAt, this, [this](int index) {
        if (m_runningRevision != m_revision || !m_inputsValid || m_cancel->load() || m_mesh)
            return;
        const auto batch = m_watcher.resultAt(index);
        if (!batch.landBatch)
            return;
        try
        {
            auto geometry = std::make_unique<QQuick3DGeometry>(this);
            configureTerrainGeometry(*geometry);
            submitMesh(*geometry, batch.landBatch, {batch.landBatchVertices, batch.landBatchIndices});
            const bool first = !m_streamingBounds;
            m_streamingBounds = std::pair{
                QVector3D(batch.mapBounds.left(), 0, -batch.mapBounds.bottom()),
                QVector3D(batch.mapBounds.right(), CoastalTerrain::BoardHeightMetres, -batch.mapBounds.top())};
            m_landPatches.append(geometry.get());
            geometry.release();
            if (first)
                emit boundsChanged();
            emit landPatchesChanged();
        }
        catch (const std::bad_alloc& error)
        {
            m_cancel->store(true);
            clearLandPatches();
            reportError(error.what());
        }
    });
    m_watcher.setPendingResultsLimit(2);
    connect(&m_watcher, &QFutureWatcher<TerrainGenerationResult>::finished, this, [this] {
        if (m_runningRevision != m_revision)
        {
            if (m_inputsValid)
                startGeneration();
            else
            {
                clearLandPatches();
                m_busy = false;
                emit busyChanged();
            }
            return;
        }
        const auto generated = m_watcher.resultAt(m_watcher.future().resultCount() - 1);
        const auto& result = generated.meshes;
        m_busy = false;
        if (!result.error.isEmpty())
        {
            clearLandPatches();
            emit busyChanged();
            reportError(result.error.toUtf8().constData());
            return;
        }
        if (result.cancelled)
        {
            clearLandPatches();
            emit busyChanged();
            reportError("Terrain generation was cancelled unexpectedly");
            return;
        }
        try
        {
            const auto land = packMesh(result.land);
            const auto water = packMesh(generated.inlandWaterRender);
            const auto edges = packMesh(result.landEdges);
            submitMesh(*this, result.land, land);
            submitSeaMesh(generated.seaRender, generated.seaWireIndices);
            submitMesh(*m_inlandWaterGeometry, generated.inlandWaterRender, water);
            submitMesh(*m_inlandWaterWireGeometry, generated.inlandWaterRender,
                       {water.first, generated.inlandWaterWireIndices});
            for (const auto& entry : {std::pair{m_inlandWaterGeometry, generated.inlandWaterRender},
                                      std::pair{m_inlandWaterWireGeometry, generated.inlandWaterRender}})
                if (entry.second)
                    entry.first->setBounds(entry.second->boundsMinimum() - QVector3D(6, 1, 6),
                                           entry.second->boundsMaximum() + QVector3D(6, 1, 6));
            submitMesh(*m_landEdgeGeometry, result.landEdges, edges);
        }
        catch (const std::bad_alloc& error)
        {
            clearLandPatches();
            emit busyChanged();
            reportError(error.what());
            return;
        }
        m_scene = result;
        m_surfaceIndex = generated.surfaceIndex;
        m_sceneMapProperty = m_contours.value<TerrainContours>().coast->property;
        m_sceneExaggeration = m_parameters.verticalExaggeration;
        m_mesh = result.land;
        clearLandPatches();
        ++m_generationCount;
        if (!m_error.isEmpty())
        {
            m_error.clear();
            emit errorChanged();
        }
        m_lastSceneBounds = sceneBounds();
        emit busyChanged();
        emit meshChanged();
        emit boundsChanged();
        m_buildings.load(m_sceneMapProperty);
    });
    connect(&m_buildings, &TerrainBuildings::loadingChanged, this, &TerrainGeometry::buildingsLoadingChanged);
    connect(&m_buildings, &TerrainBuildings::error, this, &TerrainGeometry::buildingsError);
    connect(&m_buildings, &TerrainBuildings::meshesCleared, this, [this] {
        m_lastSceneBounds = sceneBounds();
        emit boundsChanged();
    });
    connect(&m_buildings, &TerrainBuildings::meshAdded, this, [this] {
        const auto bounds = sceneBounds();
        if (bounds != m_lastSceneBounds)
        {
            m_lastSceneBounds = bounds;
            emit boundsChanged();
        }
    });
}

TerrainGeometry::~TerrainGeometry()
{
    if (m_cancel)
        m_cancel->store(true);
}

void TerrainGeometry::componentComplete()
{
    QQuick3DGeometry::componentComplete();
    if (m_inputsValid)
        applyParameters(m_parameters);
}

void TerrainGeometry::setVerticalExaggeration(float value)
{
    if (m_inputsValid && value == m_parameters.verticalExaggeration)
        return;
    auto parameters = m_parameters;
    parameters.verticalExaggeration = value;
    applyParameters(parameters);
}

void TerrainGeometry::setGridResolution(int value)
{
    if (m_inputsValid && value == m_parameters.columns)
        return;
    auto parameters = m_parameters;
    parameters.columns = parameters.rows = value;
    applyParameters(parameters);
}

void TerrainGeometry::setSeed(quint32 value)
{
    if (m_inputsValid && value == m_parameters.seed)
        return;
    auto parameters = m_parameters;
    parameters.seed = value;
    applyParameters(parameters);
}

void TerrainGeometry::setContours(const QVariant& value)
{
    if (!value.canConvert<TerrainContours>())
    {
        m_contours.clear();
        rejectInput("The terrain preview requires immutable map contour snapshots");
        return;
    }
    const auto next = value.value<TerrainContours>();
    if (m_inputsValid && m_contours.canConvert<TerrainContours>())
    {
        const auto current = m_contours.value<TerrainContours>();
        if (next.coast == current.coast && next.reclaimed == current.reclaimed && next.water == current.water)
            return;
    }
    m_contours = value;
    emit contoursChanged();
    if (m_parametersValid)
        applyParameters(m_parameters);
}

void TerrainGeometry::setInlandWaterEnabled(bool value)
{
    if (m_inputsValid && value == m_inlandWaterEnabled)
        return;
    m_inlandWaterEnabled = value;
    if (m_parametersValid)
        applyParameters(m_parameters);
    else
        emit parametersChanged();
}

void TerrainGeometry::applyParameters(const TerrainParameters& parameters)
{
    try
    {
        if (parameters.columns > 257 || parameters.rows > 257)
            throw std::invalid_argument("The 3D preview supports grid resolutions up to 257");
        const SyntheticTerrain validation(parameters);
    }
    catch (const std::invalid_argument& error)
    {
        m_parametersValid = false;
        rejectInput(error.what());
        return;
    }
    m_parametersValid = true;
    m_inputsValid = true;
    m_parameters = parameters;
    emit parametersChanged();
    if (!isComponentComplete())
        return;
    ++m_revision;
    if (m_busy)
    {
        m_cancel->store(true);
        return;
    }
    startGeneration();
}

void TerrainGeometry::startGeneration()
{
    clearLandPatches();
    if (!m_contours.canConvert<TerrainContours>())
    {
        m_busy = false;
        emit busyChanged();
        reportError("The terrain preview requires map contour snapshots");
        return;
    }
    m_runningRevision = m_revision;
    m_cancel = std::make_shared<std::atomic<bool>>(false);
    const auto contours = m_contours.value<TerrainContours>();
    const auto parameters = m_parameters;
    const bool waterEnabled = m_inlandWaterEnabled;
    const auto cancelled = m_cancel;
    m_busy = true;
    emit busyChanged();
    const bool streamLand = !m_mesh;
    m_watcher.setFuture(QtConcurrent::run(
        [contours, parameters, waterEnabled, cancelled, streamLand](QPromise<TerrainGenerationResult>& promise) {
            TerrainGenerationResult generated;
            auto& result = generated.meshes;
            try
            {
                const CoastalTerrain terrain(parameters, contours, waterEnabled, true);
                const CoastalTerrain::LandBatchCallback publish =
                    streamLand ? CoastalTerrain::LandBatchCallback([&](std::shared_ptr<const TerrainMesh> mesh) {
                        if (cancelled->load())
                            return;
                        TerrainGenerationResult batch;
                        batch.landBatch = std::move(mesh);
                        auto packed = packMesh(batch.landBatch);
                        batch.landBatchVertices = std::move(packed.first);
                        batch.landBatchIndices = std::move(packed.second);
                        batch.mapBounds = terrain.parameters().mapBounds;
                        promise.addResult(std::move(batch));
                    })
                               : CoastalTerrain::LandBatchCallback{};
                result = terrain.generateMeshes(cancelled.get(), publish);
                if (!result.cancelled && result.error.isEmpty() && result.land)
                {
                    generated.surfaceIndex = buildTerrainSurfaceIndex(result, cancelled.get());
                    const auto seaGrid = terrain.generateSeaWaveMesh(cancelled.get());
                    if (!seaGrid && !cancelled->load())
                        throw std::runtime_error("Sea wave clipping produced no water triangles");
                    generated.seaRender = buildOceanFftMesh(seaGrid, cancelled.get());
                    generated.inlandWaterRender = buildOceanFftMesh(result.inlandWater, cancelled.get());
                    generated.seaWireIndices = packWireIndices(generated.seaRender, cancelled.get());
                    generated.inlandWaterWireIndices = packWireIndices(generated.inlandWaterRender, cancelled.get());
                }
                if (cancelled->load())
                    result.cancelled = true;
            }
            catch (const std::invalid_argument& error)
            {
                result.error = QString::fromUtf8(error.what());
            }
            catch (const std::runtime_error& error)
            {
                result.error = QString::fromUtf8(error.what());
            }
            catch (const std::length_error& error)
            {
                result.error = QString::fromUtf8(error.what());
            }
            catch (const std::out_of_range& error)
            {
                result.error = QString::fromUtf8(error.what());
            }
            catch (const std::bad_alloc& error)
            {
                result.error = QString::fromUtf8(error.what());
            }
            promise.addResult(std::move(generated));
        }));
}

void TerrainGeometry::clearLandPatches()
{
    if (m_landPatches.rowCount())
    {
        m_landPatches.clear();
        emit landPatchesChanged();
    }
    if (m_streamingBounds)
    {
        m_streamingBounds.reset();
        emit boundsChanged();
    }
}

void TerrainGeometry::submitSeaMesh(const std::shared_ptr<const TerrainMesh>& mesh, const QByteArray& wireIndices)
{
    const auto packed = packMesh(mesh);
    submitMesh(*m_seaGeometry, mesh, packed);
    submitMesh(*m_seaWireGeometry, mesh, {packed.first, wireIndices});
    if (mesh)
        for (auto* geometry : {m_seaGeometry, m_seaWireGeometry})
            geometry->setBounds(mesh->boundsMinimum() - QVector3D(6, seaWaveHeightLimit(), 6),
                                mesh->boundsMaximum() + QVector3D(6, seaWaveHeightLimit(), 6));
}

QByteArray TerrainGeometry::packWireIndices(const std::shared_ptr<const TerrainMesh>& mesh,
                                            const std::atomic<bool>* cancelled)
{
    if (!mesh)
        return {};
    const auto& indices = mesh->indices();
    QByteArray result(static_cast<qsizetype>(indices.size() * 2 * sizeof(std::uint32_t)), Qt::Uninitialized);
    for (size_t i = 0; i < indices.size(); i += 3)
    {
        if ((i % 3072) == 0 && cancelled && cancelled->load())
            return {};
        const std::uint32_t edges[] = {indices[i],     indices[i + 1], indices[i + 1],
                                       indices[i + 2], indices[i + 2], indices[i]};
        std::memcpy(result.data() + i * 2 * sizeof(std::uint32_t), edges, sizeof(edges));
    }
    return result;
}

TerrainGeometry::PackedMesh TerrainGeometry::packMesh(const std::shared_ptr<const TerrainMesh>& mesh)
{
    if (!mesh)
        return {};
    QByteArray vertices;
    vertices.resize(static_cast<qsizetype>(mesh->vertices().size()) * 8 * sizeof(float));
    for (size_t i = 0; i < mesh->vertices().size(); ++i)
    {
        const auto& vertex = mesh->vertices()[i];
        const auto& uv = mesh->textureCoordinates()[i];
        const float packed[]{vertex.position.x(),
                             vertex.position.y(),
                             vertex.position.z(),
                             vertex.normal.x(),
                             vertex.normal.y(),
                             vertex.normal.z(),
                             uv.x(),
                             uv.y()};
        std::memcpy(vertices.data() + i * sizeof(packed), packed, sizeof(packed));
    }
    const QByteArray indices(reinterpret_cast<const char*>(mesh->indices().data()),
                             static_cast<qsizetype>(mesh->indices().size()) * sizeof(std::uint32_t));
    return {std::move(vertices), indices};
}

void TerrainGeometry::submitMesh(QQuick3DGeometry& geometry, const std::shared_ptr<const TerrainMesh>& mesh,
                                 const PackedMesh& packed)
{
    // Pack every surface first; Qt then synchronizes owned buffer copies.
    geometry.setVertexData(packed.first);
    geometry.setIndexData(packed.second);
    geometry.setBounds(mesh ? mesh->boundsMinimum() : QVector3D(), mesh ? mesh->boundsMaximum() : QVector3D());
    geometry.update();
}

void TerrainGeometry::rejectInput(const char* message)
{
    m_inputsValid = false;
    ++m_revision;
    if (m_cancel)
        m_cancel->store(true);
    reportError(message);
}

void TerrainGeometry::reportError(const char* message)
{
    m_error = QString::fromUtf8(message);
    qWarning().noquote() << "Unable to generate synthetic terrain:" << m_error;
    emit errorChanged();
}

QVariantMap TerrainGeometry::pickRay(const QVector3D& origin, const QVector3D& direction, double maximumDistance,
                                     bool includeBuildings) const
{
    std::optional<TerrainRayHit> nearest;
    QString surface;
    try
    {
        const auto sample = [&](const std::shared_ptr<const TerrainMesh>& mesh, const QString& name,
                                bool doubleSided = false) {
            if (!mesh)
                return;
            const auto hit = mesh->intersectRay(origin, direction, maximumDistance, doubleSided);
            if (hit && (!nearest || hit->distance < nearest->distance))
            {
                nearest = hit;
                surface = name;
            }
        };
        sample(m_scene.land, QStringLiteral("land"));
        sample(m_scene.landEdges, QStringLiteral("landEdge"), true);
        sample(m_scene.sea, QStringLiteral("sea"));
        sample(m_scene.inlandWater, QStringLiteral("inlandWater"));
        if (includeBuildings)
            for (const auto& building : m_buildings.meshes())
                sample(building, QStringLiteral("building"));
        if (!nearest)
            return {{QStringLiteral("hit"), false}};
        const auto& property = m_sceneMapProperty;
        if (!std::isfinite(property.mapBuildScale) || property.mapBuildScale <= 0 || !std::isfinite(property.centerX)
            || !std::isfinite(property.centerY))
            throw std::invalid_argument("Terrain picking requires valid map coordinate transforms");
        const QPointF map = SyntheticTerrain::mapPosition(nearest->position);
        return {{QStringLiteral("hit"), true},
                {QStringLiteral("worldPosition"), QVariant::fromValue(nearest->position)},
                {QStringLiteral("mapPosition"), map},
                {QStringLiteral("longitude"), property.centerX + map.x() / property.mapBuildScale},
                {QStringLiteral("latitude"),
                 WGS84WEBMERCATOR_TO_WGS84(property.centerY + map.y() / property.mapBuildScale)},
                {QStringLiteral("elevationMetres"),
                 surface == QStringLiteral("building") || surface == QStringLiteral("landEdge") ? nearest->position.y()
                 : surface == QStringLiteral("land")
                     ? CoastalTerrain::BoardHeightMetres
                           + (nearest->position.y() - CoastalTerrain::BoardHeightMetres) / m_sceneExaggeration
                     : nearest->position.y() / m_sceneExaggeration},
                {QStringLiteral("surface"), surface}};
    }
    catch (const std::invalid_argument& error)
    {
        qWarning() << "Unable to pick terrain:" << error.what();
        return {{QStringLiteral("hit"), false}, {QStringLiteral("error"), QString::fromUtf8(error.what())}};
    }
}

QVariantMap TerrainGeometry::mapCoordinates(double x, double z) const
{
    if (!m_mesh || !m_surfaceIndex || !std::isfinite(x) || !std::isfinite(z))
        return {{QStringLiteral("visible"), false}};
    if (!terrainSurfaceHeight(*m_surfaceIndex, x, z))
        return {{QStringLiteral("visible"), false}};
    const auto& property = m_sceneMapProperty;
    if (!std::isfinite(property.mapBuildScale) || property.mapBuildScale <= 0 || !std::isfinite(property.centerX)
        || !std::isfinite(property.centerY))
    {
        qWarning() << "Invalid map transform for terrain coordinates";
        return {{QStringLiteral("visible"), false}};
    }
    const double latitude = WGS84WEBMERCATOR_TO_WGS84(property.centerY - z / property.mapBuildScale);
    const double metresPerUnit =
        111319.4907777778 * std::cos(latitude * std::acos(-1.0) / 180.0) / property.mapBuildScale;
    return {{QStringLiteral("visible"), true},
            {QStringLiteral("longitude"), property.centerX + x / property.mapBuildScale},
            {QStringLiteral("latitude"), latitude},
            {QStringLiteral("metresPerUnit"), metresPerUnit}};
}

QVariantMap TerrainGeometry::flightPosition(double latitude, double longitude, double altitudeFeet) const
{
    const auto position = flightWorldPosition(latitude, longitude, altitudeFeet);
    if (!position)
        return {{QStringLiteral("visible"), false}};
    return {{QStringLiteral("visible"), true}, {QStringLiteral("position"), QVariant::fromValue(*position)}};
}

std::optional<QVector3D> TerrainGeometry::flightWorldPosition(double latitude, double longitude,
                                                              double altitudeFeet) const
{
    if (!m_mesh)
        return std::nullopt;
    if (!std::isfinite(altitudeFeet))
    {
        qWarning() << "Invalid flight altitude";
        return std::nullopt;
    }
    auto position = surfaceWorldPosition(latitude, longitude);
    if (position)
        position->setY(static_cast<float>(std::max(double(position->y()) + 100.0, altitudeFeet * 0.3048)));
    return position;
}

QVariantMap TerrainGeometry::groundPosition(double latitude, double longitude) const
{
    const auto position = surfaceWorldPosition(latitude, longitude);
    if (!position)
        return {{QStringLiteral("visible"), false}};
    return {{QStringLiteral("visible"), true}, {QStringLiteral("position"), QVariant::fromValue(*position)}};
}

QRectF TerrainGeometry::buildingLabelBounds(const QVariantList& frustum) const
{
    if (!m_mesh)
        return {};
    if (frustum.size() != 8)
    {
        qWarning() << "Building label view frustum must have eight corners";
        return {};
    }
    std::array<QVector3D, 8> corners;
    for (qsizetype i = 0; i < frustum.size(); ++i)
    {
        if (!frustum[i].canConvert<QVector3D>())
        {
            qWarning() << "Invalid building label view frustum";
            return {};
        }
        corners[i] = frustum[i].value<QVector3D>();
        const auto& p = corners[i];
        if (!std::isfinite(p.x()) || !std::isfinite(p.y()) || !std::isfinite(p.z()))
        {
            qWarning() << "Invalid building label view frustum";
            return {};
        }
    }

    QVector3D minimum = m_mesh->boundsMinimum();
    QVector3D maximum = m_mesh->boundsMaximum();
    for (const auto& mesh : {m_scene.sea, m_scene.inlandWater})
        if (mesh)
        {
            minimum.setX(std::min(minimum.x(), mesh->boundsMinimum().x()));
            minimum.setY(std::min(minimum.y(), mesh->boundsMinimum().y()));
            minimum.setZ(std::min(minimum.z(), mesh->boundsMinimum().z()));
            maximum.setX(std::max(maximum.x(), mesh->boundsMaximum().x()));
            maximum.setY(std::max(maximum.y(), mesh->boundsMaximum().y()));
            maximum.setZ(std::max(maximum.z(), mesh->boundsMaximum().z()));
        }

    double minX = std::numeric_limits<double>::infinity();
    double maxX = -minX;
    double minZ = minX;
    double maxZ = -minX;
    const auto include = [&](const QVector3D& point) {
        minX = std::min(minX, double(point.x()));
        maxX = std::max(maxX, double(point.x()));
        minZ = std::min(minZ, double(point.z()));
        maxZ = std::max(maxZ, double(point.z()));
    };
    // Clip the view frustum to the terrain's height range before finding its footprint.
    for (const auto& point : corners)
        if (point.y() >= minimum.y() && point.y() <= maximum.y())
            include(point);
    constexpr int edges[][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6},
                                {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    for (const auto& edge : edges)
    {
        const auto& a = corners[edge[0]];
        const auto& b = corners[edge[1]];
        if (a.y() == b.y())
            continue;
        for (const double height : {double(minimum.y()), double(maximum.y())})
        {
            const double t = (height - a.y()) / (b.y() - a.y());
            if (t >= 0 && t <= 1)
                include(a + (b - a) * float(t));
        }
    }
    if (!std::isfinite(minX) || maxX < minimum.x() || minX > maximum.x() || maxZ < minimum.z() || minZ > maximum.z())
        return {};

    // Keep the candidate set stable while the camera moves within the same tiles.
    constexpr double tileSize = 1000.0;
    minX = std::floor((std::max(minX, double(minimum.x())) - 1) / tileSize) * tileSize;
    maxX = std::ceil((std::min(maxX, double(maximum.x())) + 1) / tileSize) * tileSize;
    minZ = std::floor((std::max(minZ, double(minimum.z())) - 1) / tileSize) * tileSize;
    maxZ = std::ceil((std::min(maxZ, double(maximum.z())) + 1) / tileSize) * tileSize;
    const auto& property = m_sceneMapProperty;
    if (!std::isfinite(property.mapBuildScale) || property.mapBuildScale <= 0 || !std::isfinite(property.centerX)
        || !std::isfinite(property.centerY))
    {
        qWarning() << "Invalid map transform for building label bounds";
        return {};
    }
    const double left = property.centerX + minX / property.mapBuildScale;
    const double right = property.centerX + maxX / property.mapBuildScale;
    const double top = WGS84WEBMERCATOR_TO_WGS84(property.centerY - maxZ / property.mapBuildScale);
    const double bottom = WGS84WEBMERCATOR_TO_WGS84(property.centerY - minZ / property.mapBuildScale);
    return QRectF(QPointF(left, top), QPointF(right, bottom));
}

std::optional<QVector3D> TerrainGeometry::surfaceWorldPosition(double latitude, double longitude) const
{
    if (!m_mesh)
        return std::nullopt;
    if (!std::isfinite(latitude) || !std::isfinite(longitude) || std::abs(latitude) >= 85 || std::abs(longitude) > 180)
    {
        qWarning() << "Invalid terrain marker coordinates";
        return std::nullopt;
    }
    const auto& property = m_sceneMapProperty;
    if (!std::isfinite(property.mapBuildScale) || property.mapBuildScale <= 0 || !std::isfinite(property.centerX)
        || !std::isfinite(property.centerY))
    {
        qWarning() << "Invalid map transform for terrain marker position";
        return std::nullopt;
    }
    const float x = X_WGS84_BUILD_COORD_TO_MAP_COORD(longitude, property);
    const float z = -Y_WGS84_BUILD_COORD_TO_MAP_COORD(latitude, property);
    const auto [minimum, maximum] = sceneBounds();
    if (x < minimum.x() || x > maximum.x() || z < minimum.z() || z > maximum.z())
        return std::nullopt;
    const auto surface = m_surfaceIndex ? terrainSurfaceHeight(*m_surfaceIndex, x, z) : std::nullopt;
    if (!surface)
        return std::nullopt;
    return QVector3D(x, *surface, z);
}

QVector3D TerrainGeometry::terrainCenter() const
{
    if (!m_mesh && !m_streamingBounds)
        return {};
    const auto [minimum, maximum] = sceneBounds();
    return QVector3D((static_cast<double>(minimum.x()) + maximum.x()) / 2,
                     (static_cast<double>(minimum.y()) + maximum.y()) / 2,
                     (static_cast<double>(minimum.z()) + maximum.z()) / 2);
}

float TerrainGeometry::terrainRadius() const
{
    if (!m_mesh && !m_streamingBounds)
        return 0;
    const auto [minimum, maximum] = sceneBounds();
    return std::hypot(static_cast<double>(maximum.x()) - minimum.x(), static_cast<double>(maximum.y()) - minimum.y(),
                      static_cast<double>(maximum.z()) - minimum.z())
           / 2;
}

std::pair<QVector3D, QVector3D> TerrainGeometry::sceneBounds() const
{
    if (!m_mesh)
        return m_streamingBounds.value_or(std::pair{QVector3D{}, QVector3D{}});
    auto minimum = m_mesh->boundsMinimum();
    auto maximum = m_mesh->boundsMaximum();
    for (const auto& mesh : {m_scene.sea, m_scene.inlandWater})
        if (mesh)
            for (int axis = 0; axis < 3; ++axis)
            {
                minimum[axis] = std::min(minimum[axis], mesh->boundsMinimum()[axis]);
                maximum[axis] = std::max(maximum[axis], mesh->boundsMaximum()[axis]);
            }
    for (const auto& mesh : m_buildings.meshes())
        for (int axis = 0; axis < 3; ++axis)
        {
            minimum[axis] = std::min(minimum[axis], mesh->boundsMinimum()[axis]);
            maximum[axis] = std::max(maximum[axis], mesh->boundsMaximum()[axis]);
        }
    return {minimum, maximum};
}
