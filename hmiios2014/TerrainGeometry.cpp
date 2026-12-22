#include "TerrainGeometry.h"
#include "TerrainRoads.h"
#include "geoTransform.h"

#include <QDebug>
#include <QtConcurrent/QtConcurrentRun>

#include <cmath>
#include <algorithm>
#include <array>
#include <cstring>
#include <new>
#include <stdexcept>

TerrainGeometry::TerrainGeometry(QQuick3DObject* parent)
    : QQuick3DGeometry(parent), m_seaGeometry(new QQuick3DGeometry(this)),
      m_inlandWaterGeometry(new QQuick3DGeometry(this)), m_hdb(this)
{
    m_parameters.verticalExaggeration = 5;
    m_parameters.maximumElevationMetres = 0;
    for (auto* geometry : std::array<QQuick3DGeometry*, 3>{
         this, m_seaGeometry, m_inlandWaterGeometry})
    {
        geometry->setStride(8 * sizeof(float));
        geometry->setPrimitiveType(PrimitiveType::Triangles);
        geometry->addAttribute(Attribute::PositionSemantic, 0, Attribute::F32Type);
        geometry->addAttribute(Attribute::NormalSemantic, 3 * sizeof(float), Attribute::F32Type);
        geometry->addAttribute(Attribute::TexCoordSemantic, 6 * sizeof(float), Attribute::F32Type);
        geometry->addAttribute(Attribute::IndexSemantic, 0, Attribute::U32Type);
    }
    connect(&m_watcher, &QFutureWatcher<TerrainGenerationResult>::finished, this, [this] {
        if (m_runningRevision != m_revision)
        {
            if (m_inputsValid)
                startGeneration();
            else
            {
                m_busy = false;
                emit busyChanged();
            }
            return;
        }
        const auto generated = m_watcher.result();
        const auto& result = generated.meshes;
        m_busy = false;
        if (!result.error.isEmpty())
        {
            emit busyChanged();
            reportError(result.error.toUtf8().constData());
            return;
        }
        if (result.cancelled)
        {
            emit busyChanged();
            reportError("Terrain generation was cancelled unexpectedly");
            return;
        }
        try
        {
            const auto land = packMesh(result.land);
            const auto sea = packMesh(result.sea);
            const auto water = packMesh(result.inlandWater);
            submitMesh(*this, result.land, land);
            submitMesh(*m_seaGeometry, result.sea, sea);
            submitMesh(*m_inlandWaterGeometry, result.inlandWater, water);
        }
        catch (const std::bad_alloc& error)
        {
            emit busyChanged();
            reportError(error.what());
            return;
        }
        m_scene = result;
        m_surfaceIndex = generated.surfaceIndex;
        m_sceneMapProperty = m_contours.value<TerrainContours>().coast->property;
        m_sceneExaggeration = m_parameters.verticalExaggeration;
        m_mesh = result.land;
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
        m_hdb.load(m_sceneMapProperty);
    });
    connect(&m_hdb, &TerrainHdb::loadingChanged, this, &TerrainGeometry::hdbLoadingChanged);
    connect(&m_hdb, &TerrainHdb::error, this, &TerrainGeometry::hdbError);
    connect(&m_hdb, &TerrainHdb::meshesCleared, this, [this] {
        m_lastSceneBounds = sceneBounds();
        emit boundsChanged();
    });
    connect(&m_hdb, &TerrainHdb::meshAdded, this, [this] {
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
    m_watcher.setFuture(QtConcurrent::run([contours, parameters, waterEnabled, cancelled] {
        TerrainGenerationResult generated;
        auto& result = generated.meshes;
        try
        {
            result = CoastalTerrain(parameters, contours, waterEnabled).generateMeshes(cancelled.get());
            if (!result.cancelled && result.error.isEmpty() && result.land)
                generated.surfaceIndex = buildTerrainSurfaceIndex(result, cancelled.get());
            if (cancelled->load())
                result.cancelled = true;
        }
        catch (const std::invalid_argument& error) { result.error = QString::fromUtf8(error.what()); }
        catch (const std::runtime_error& error) { result.error = QString::fromUtf8(error.what()); }
        catch (const std::length_error& error) { result.error = QString::fromUtf8(error.what()); }
        catch (const std::out_of_range& error) { result.error = QString::fromUtf8(error.what()); }
        catch (const std::bad_alloc& error) { result.error = QString::fromUtf8(error.what()); }
        return generated;
    }));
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
        const float packed[]{vertex.position.x(), vertex.position.y(), vertex.position.z(),
                             vertex.normal.x(), vertex.normal.y(), vertex.normal.z(), uv.x(), uv.y()};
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
    geometry.setBounds(mesh ? mesh->boundsMinimum() : QVector3D(),
                       mesh ? mesh->boundsMaximum() : QVector3D());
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

QVariantMap TerrainGeometry::pickRay(const QVector3D& origin, const QVector3D& direction,
                                    double maximumDistance) const
{
    std::optional<TerrainRayHit> nearest;
    QString surface;
    try
    {
        const auto sample = [&](const std::shared_ptr<const TerrainMesh>& mesh, const QString& name) {
            if (!mesh)
                return;
            const auto hit = mesh->intersectRay(origin, direction, maximumDistance);
            if (hit && (!nearest || hit->distance < nearest->distance))
            {
                nearest = hit;
                surface = name;
            }
        };
        sample(m_scene.land, QStringLiteral("land"));
        sample(m_scene.sea, QStringLiteral("sea"));
        sample(m_scene.inlandWater, QStringLiteral("inlandWater"));
        for (const auto& building : m_hdb.meshes())
            sample(building, QStringLiteral("hdbBuilding"));
        if (!nearest)
            return {{QStringLiteral("hit"), false}};
        const auto& property = m_sceneMapProperty;
        if (!std::isfinite(property.mapBuildScale) || property.mapBuildScale <= 0
            || !std::isfinite(property.centerX) || !std::isfinite(property.centerY))
            throw std::invalid_argument("Terrain picking requires valid map coordinate transforms");
        const QPointF map = SyntheticTerrain::mapPosition(nearest->position);
        return {{QStringLiteral("hit"), true},
                {QStringLiteral("worldPosition"), QVariant::fromValue(nearest->position)},
                {QStringLiteral("mapPosition"), map},
                {QStringLiteral("longitude"), property.centerX + map.x() / property.mapBuildScale},
                {QStringLiteral("latitude"), WGS84WEBMERCATOR_TO_WGS84(property.centerY + map.y() / property.mapBuildScale)},
                {QStringLiteral("elevationMetres"),
                 surface == QStringLiteral("hdbBuilding")
                     ? nearest->position.y()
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
    if (!std::isfinite(property.mapBuildScale) || property.mapBuildScale <= 0
        || !std::isfinite(property.centerX) || !std::isfinite(property.centerY))
    {
        qWarning() << "Invalid map transform for terrain coordinates";
        return {{QStringLiteral("visible"), false}};
    }
    const double latitude = WGS84WEBMERCATOR_TO_WGS84(property.centerY - z / property.mapBuildScale);
    const double metresPerUnit = 111319.4907777778 * std::cos(latitude * std::acos(-1.0) / 180.0)
                                 / property.mapBuildScale;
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
    return {{QStringLiteral("visible"), true},
            {QStringLiteral("position"), QVariant::fromValue(*position)}};
}

std::optional<QVector3D> TerrainGeometry::flightWorldPosition(double latitude, double longitude, double altitudeFeet) const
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
    return {{QStringLiteral("visible"), true},
            {QStringLiteral("position"), QVariant::fromValue(*position)}};
}

std::optional<QVector3D> TerrainGeometry::surfaceWorldPosition(double latitude, double longitude) const
{
    if (!m_mesh)
        return std::nullopt;
    if (!std::isfinite(latitude) || !std::isfinite(longitude)
        || std::abs(latitude) >= 85 || std::abs(longitude) > 180)
    {
        qWarning() << "Invalid terrain marker coordinates";
        return std::nullopt;
    }
    const auto& property = m_sceneMapProperty;
    if (!std::isfinite(property.mapBuildScale) || property.mapBuildScale <= 0
        || !std::isfinite(property.centerX) || !std::isfinite(property.centerY))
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
    if (!m_mesh)
        return {};
    const auto [minimum, maximum] = sceneBounds();
    return QVector3D((static_cast<double>(minimum.x()) + maximum.x()) / 2,
                     (static_cast<double>(minimum.y()) + maximum.y()) / 2,
                     (static_cast<double>(minimum.z()) + maximum.z()) / 2);
}

float TerrainGeometry::terrainRadius() const
{
    if (!m_mesh)
        return 0;
    const auto [minimum, maximum] = sceneBounds();
    return std::hypot(static_cast<double>(maximum.x()) - minimum.x(),
                      static_cast<double>(maximum.y()) - minimum.y(),
                      static_cast<double>(maximum.z()) - minimum.z()) / 2;
}

std::pair<QVector3D, QVector3D> TerrainGeometry::sceneBounds() const
{
    auto minimum = m_mesh->boundsMinimum();
    auto maximum = m_mesh->boundsMaximum();
    for (const auto& mesh : {m_scene.sea, m_scene.inlandWater})
        if (mesh)
            for (int axis = 0; axis < 3; ++axis)
            {
                minimum[axis] = std::min(minimum[axis], mesh->boundsMinimum()[axis]);
                maximum[axis] = std::max(maximum[axis], mesh->boundsMaximum()[axis]);
            }
    for (const auto& mesh : m_hdb.meshes())
        for (int axis = 0; axis < 3; ++axis)
        {
            minimum[axis] = std::min(minimum[axis], mesh->boundsMinimum()[axis]);
            maximum[axis] = std::max(maximum[axis], mesh->boundsMaximum()[axis]);
        }
    return {minimum, maximum};
}
