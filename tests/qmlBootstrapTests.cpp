#include <QColor>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QImageReader>
#include <QJSValue>
#include <QKeyEvent>
#include <QMatrix4x4>
#include <QMetaEnum>
#include <QMetaObject>
#include <QMetaProperty>
#include <QMouseEvent>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlListReference>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSGRendererInterface>
#include <QSet>
#include <QSurfaceFormat>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QTimer>
#include <QTranslator>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QWheelEvent>
#include <QtCore/qtestsupport_core.h>
#include <qqml.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <map>

#include "MapViewModel.h"
#ifdef HMIIOS_ENABLE_3D_TERRAIN
#include <QQuick3DObject>

#include <shapefil.h>

#include "AircraftGeometry.h"
#include "TerrainBuildingLabelItem.h"
#include "TerrainBuildingLabels.h"
#include "TerrainFlightTrailGeometry.h"
#include "TerrainGeometry.h"
#include "TerrainLandUseGeometry.h"
#include "TerrainRoadGeometry.h"
#include "TerrainRoads.h"
#include "busRoute.h"
#include "geoTransform.h"
#include "landUseMask.h"
#include "liveMarkerLabels.h"
#include "mrt.h"
#include "ocean_fft/OceanFftTexture.h"
#include "roadGraph.h"
#endif
#ifdef HMIIOS_TERRAIN_MAP_TEST
#include "layerParser.h"
#endif

class TestMapRenderer : public QQuickItem
{
    Q_OBJECT

public:
    explicit TestMapRenderer(QQuickItem* parent = nullptr) : QQuickItem(parent)
    {
        setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    }
    int navigationEvents = 0;

protected:
    bool event(QEvent* event) override
    {
        if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseMove
            || event->type() == QEvent::Wheel)
            ++navigationEvents;
        return QQuickItem::event(event);
    }
};

class TestConfigService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap values READ values NOTIFY valuesChanged)
    Q_PROPERTY(QStringList hiddenLandUseTypes READ hiddenLandUseTypes NOTIFY valuesChanged)

public:
    QVariantMap values() const { return m_values; }
    std::uint64_t landUsageMask() const
    {
        return m_values.value(QStringLiteral("display.landUsageMask")).toString().toULongLong(nullptr, 0);
    }
    QStringList hiddenLandUseTypes() const { return hiddenLandUseTypesFromMask(landUsageMask()); }

    Q_INVOKABLE bool setValue(const QString& group, const QString& name, const QString& value)
    {
        const QString key = group + QLatin1Char('.') + name;
        if (!m_values.contains(key))
            return false;
        m_values.insert(key, value);
        emit valuesChanged();
        return true;
    }
    Q_INVOKABLE bool setLandUseTypeVisible(const QString& type, bool visible)
    {
        std::uint64_t mask = landUsageMask();
        return !m_rejectLandUsageFilter && setLandUseMaskBit(mask, type, visible)
               && setValue(QStringLiteral("display"), QStringLiteral("landUsageMask"), QString::number(mask));
    }
    void setRejectLandUsageFilter(bool reject) { m_rejectLandUsageFilter = reject; }

signals:
    void valuesChanged();

private:
    bool m_rejectLandUsageFilter = false;
    QVariantMap m_values{
        {QStringLiteral("app.language"), QStringLiteral("en")},
        {QStringLiteral("app.theme"), QStringLiteral("dark")},
        {QStringLiteral("display.vsync"), QStringLiteral("true")},
        {QStringLiteral("display.terrainAmbientOcclusion"), QStringLiteral("true")},
        {QStringLiteral("display.terrainAntialiasing"), QStringLiteral("0")},
        {QStringLiteral("display.terrainWaves"), QStringLiteral("true")},
        {QStringLiteral("display.landUsageMask"), QStringLiteral("0xffffffffffffffff")},
        {QStringLiteral("terrainCamera.panX"), QStringLiteral("0")},
        {QStringLiteral("terrainCamera.panY"), QStringLiteral("0")},
        {QStringLiteral("terrainCamera.panZ"), QStringLiteral("0")},
        {QStringLiteral("terrainCamera.pitch"), QStringLiteral("40")},
        {QStringLiteral("terrainCamera.roll"), QStringLiteral("0")},
        {QStringLiteral("terrainCamera.yaw"), QStringLiteral("35")},
        {QStringLiteral("terrainCamera.zoomScale"), QStringLiteral("1")},
        {QStringLiteral("terrainSun.azimuth"), QStringLiteral("210")},
        {QStringLiteral("terrainSun.elevation"), QStringLiteral("30")},
    };
};

class TestBusService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList arrivals READ arrivals NOTIFY stateChanged)
    Q_PROPERTY(QVariantList routes READ routes NOTIFY routesChanged)
    Q_PROPERTY(QString currentStopCode READ currentStopCode CONSTANT)

public:
    TestBusService()
    {
        const QVariantMap nextBus{{QStringLiteral("estimatedArrival"), QString()}};
        for (int i = 0; i < 20; ++i)
        {
            m_arrivals.append(QVariantMap{
                {QStringLiteral("serviceNo"), QString::number(10 + i)},
                {QStringLiteral("nextBus"), nextBus},
                {QStringLiteral("nextBus2"), nextBus},
                {QStringLiteral("nextBus3"), nextBus},
            });
        }
    }
    QVariantList arrivals() const { return m_arrivals; }
    QVariantList routes() const { return m_routes; }
    void setRoutes(const QVariantList& routes)
    {
        m_routes = routes;
        emit routesChanged();
    }
    void setArrivals(const QVariantList& arrivals)
    {
        m_arrivals = arrivals;
        emit stateChanged();
    }
    QString currentStopCode() const { return QStringLiteral("12345"); }

    Q_INVOKABLE void fetchBusRoute(const QString&, const QString&) {}
    Q_INVOKABLE void trackBusStop(const QString&, const QString&) {}
    Q_INVOKABLE void clearBusInfo() {}
signals:
    void stateChanged();
    void routesChanged();

private:
    QVariantList m_arrivals;
    QVariantList m_routes;
};

class TestFlightService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList aircraft READ aircraft NOTIFY trackingTableChanged)
public:
    QVariantList aircraft() const { return m_aircraft; }
    void setAircraft(const QVariantList& aircraft)
    {
        m_aircraft = aircraft;
        emit trackingTableChanged();
    }
signals:
    void trackingTableChanged();

private:
    QVariantList m_aircraft;
};

class TestController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY settingsChanged)
    Q_PROPERTY(int fps READ fps CONSTANT)
    Q_PROPERTY(bool fullscreen READ fullscreen CONSTANT)
    Q_PROPERTY(bool maximized READ maximized CONSTANT)
    Q_PROPERTY(bool vsyncEnabled READ vsyncEnabled NOTIFY settingsChanged)
#ifdef HMIIOS_ENABLE_3D_TERRAIN
    Q_PROPERTY(QVariant terrainRoadSources READ terrainRoadSources NOTIFY terrainRoadSourcesChanged)
    Q_PROPERTY(int terrainBuildingLabelsRevision READ terrainBuildingLabelsRevision NOTIFY terrainBuildingLabelsChanged)
#endif

public:
#ifdef HMIIOS_ENABLE_3D_TERRAIN
    TestController()
    {
        auto roads = std::make_shared<LayerGeometry>();
        roads->vertices = {{-12000, 5000, 0}, {12000, 5000, 0}};
        roads->rings = {0, 2};
        roads->renderType = {3};
        const auto empty = std::make_shared<const LayerGeometry>();
        m_roadSources = {roads, empty, empty, roads, std::make_shared<const QList<BusRoute>>(), {}, roads};
    }
    QVariant terrainRoadSources() const { return QVariant::fromValue(m_roadSources); }
    int terrainBuildingLabelsRevision() const { return m_buildingLabelsRevision; }
    int buildingLabelQueries() const { return m_buildingLabelQueries; }
    Q_INVOKABLE QVariantList terrainBuildingLabels(const QRectF& bounds)
    {
        ++m_buildingLabelQueries;
        return m_buildingLabels.inBounds(bounds);
    }
    void setBuildingLabels(const QVariantList& labels)
    {
        auto geometry = std::make_shared<LayerGeometry>();
        for (const auto& entry : labels)
        {
            const auto label = entry.toMap();
            geometry->labels.push_back({label.value(QStringLiteral("longitude")).toDouble(),
                                        label.value(QStringLiteral("latitude")).toDouble(), 0, false,
                                        label.value(QStringLiteral("text")).toString().toStdString()});
        }
        setBuildingGeometry(std::move(geometry));
    }
    void setBuildingGeometry(std::shared_ptr<const LayerGeometry> geometry)
    {
        m_buildingLabels.reset(std::move(geometry));
        ++m_buildingLabelsRevision;
        emit terrainBuildingLabelsChanged();
    }
    Q_INVOKABLE QVariantList terrainRailwayStations() const { return mrtStations(); }
    void setBusRoutes(const QList<BusRoute>& routes, std::shared_ptr<const RoadGraph> graph = {})
    {
        m_roadSources.busRoutes = std::make_shared<const QList<BusRoute>>(routes);
        m_roadSources.roadGraph = std::move(graph);
        emit terrainRoadSourcesChanged();
    }
    Q_INVOKABLE QString terrainFlightLabel(const QString& callsign, int altitudeFeet) const
    {
        return flightMarkerLabel(callsign, altitudeFeet);
    }
    Q_INVOKABLE QString terrainBusLabel(const QString& service, const QString& queue, const QVariantMap& bus) const
    {
        return busMarkerLabel(service, queue, bus.value(QStringLiteral("estimatedArrival")).toString(),
                              bus.value(QStringLiteral("load")).toString(),
                              bus.value(QStringLiteral("type")).toString());
    }
    Q_INVOKABLE QColor terrainLayerColor(int index) const
    {
        if (index == 3)
            return QColor::fromRgbF(0.9, 0.1, 0.2, 0.7);
        if (index == 5)
            return QColor::fromRgbF(0.0, 0.7, 0.0, 0.7);
        if (index == 7)
            return QColor::fromRgbF(0.8, 0.4, 0.2, 0.7);
        if (index == 9)
            return QColor::fromRgbF(0.8, 0.1, 0.4, 0.7);
        if (index == 19)
            return QColor::fromRgbF(0.1, 0.1, 0.9, 0.7);
        if (index == 21)
            return QColor::fromRgbF(0.24, 0.14, 0.08, 0.7);
        if (index == 12)
            return QColor::fromRgbF(0.7, 0.7, 0.7, 0.5);
        if (index == 14)
            return QColor::fromRgbF(0.9, 0.9, 0.1, 0.3);
        if (index == 18)
            return QColor::fromRgbF(0.1, 0.1, 0.2, 0.1);
        if (index == 20)
            return QColor::fromRgbF(0.0, 1.0, 0.0, 0.6);
        if (index == 26)
            return QColor::fromRgbF(1.0, 0.65, 0.0, 0.92);
        if (index == 28)
            return QColor::fromRgbF(1.0, 0.65, 0.0, 0.5);
        if (index == 30)
            return QColor::fromRgbF(0.0, 0.85, 0.85, 0.9);
        if (index == 32)
            return QColor::fromRgbF(0.75, 0.0, 0.0, 0.7);
        return QColor::fromRgbF(0.7, 0.7, 0.7, 0.7);
    }
#endif
    QString statusMessage() const { return m_statusMessage; }
    int fps() const { return 0; }
    bool fullscreen() const { return false; }
    bool maximized() const { return false; }
    bool vsyncEnabled() const { return m_vsyncEnabled; }
    QString lastDisplayGroup() const { return m_lastDisplayGroup; }
    int lastDisplayGroupState() const { return m_lastDisplayGroupState; }
#ifdef HMIIOS_ENABLE_3D_TERRAIN
    Q_INVOKABLE QVariant terrainContours() const
    {
#ifdef HMIIOS_TERRAIN_MAP_TEST
        if (m_mapContours.isValid())
            return m_mapContours;
#endif
        const auto polygons = [](const std::vector<std::vector<Vertex>>& rings) {
            auto geometry = std::make_shared<LayerGeometry>();
            geometry->rings.push_back(0);
            for (const auto& ring : rings)
            {
                geometry->vertices.insert(geometry->vertices.end(), ring.begin(), ring.end());
                geometry->rings.push_back(static_cast<int>(geometry->vertices.size()));
                geometry->renderType.push_back(5);
            }
            return geometry;
        };
        auto coast = polygons({{{-16000, -12000, 0}, {16000, -12000, 0}, {16000, 12000, 0}, {-16000, 12000, 0}},
                               {{-8000, -4000, 0}, {-6000, -4000, 0}, {-6000, -2000, 0}, {-8000, -2000, 0}},
                               { {17000, 1000, 0},
                                 {17250, 1000, 0},
                                 {17250, 1250, 0},
                                 {17000, 1250, 0} }});
        coast->property.centerX = 103.84810f;
        coast->property.centerY = WGS84_TO_WGS84WEBMERCATOR(1.35059);
        return QVariant::fromValue(TerrainContours{coast, polygons({}),
                                                   polygons(
                                                       {{ {-1000, -1000, 0},
                                                          {1000, -1000, 0},
                                                          {1000, 1000, 0},
                                                          {-1000, 1000, 0} }})});
    }
#endif
#ifdef HMIIOS_TERRAIN_MAP_TEST
    bool loadTerrainMap()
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
        if (base->vertices.empty() || lakes->vertices.empty() || built->vertices.empty())
        {
            qCritical() << "The terrain water map test requires the bundled map contours";
            return false;
        }
        m_mapContours = QVariant::fromValue(TerrainContours{base, built, lakes});
        options.useWgs84BuildTransform = false;
        ShapefileLayerParser mainRoads("./sgMap/singapore.osm-mainroads");
        m_roadSources.mainRoads = std::make_shared<const LayerGeometry>(mainRoads.parse(options));
        ShapefileLayerParser minorRoads("./sgMap/singapore.osm-minorroads");
        m_roadSources.minorRoads = std::make_shared<const LayerGeometry>(minorRoads.parse(options));
        ShapefileLayerParser motorways("./sgMap/singapore.osm-motorways");
        m_roadSources.motorWays = std::make_shared<const LayerGeometry>(motorways.parse(options));
        ShapefileLayerParser airWays("./sgMap/singapore.osm-aeroways");
        m_roadSources.airWays = std::make_shared<const LayerGeometry>(airWays.parse(options));
        options.useWgs84BuildTransform = true;
        ShapefileLayerParser railways("./sgMap/railways");
        m_roadSources.railways = std::make_shared<const LayerGeometry>(railways.parse(options));
        return true;
    }
#endif

    Q_INVOKABLE void setFullscreenRequested(bool) {}
    Q_INVOKABLE void minimizeWindow() {}
    Q_INVOKABLE void toggleMaximized() {}
    Q_INVOKABLE void startWindowMove() {}
    Q_INVOKABLE void startWindowResize(int) {}
    Q_INVOKABLE void setVsyncEnabled(bool enabled)
    {
        m_vsyncEnabled = enabled;
        emit settingsChanged();
    }
    Q_INVOKABLE void exitApplication() {}
    Q_INVOKABLE void centerMap() {}
    Q_INVOKABLE int displayGroupState(const QString&) const { return Qt::Checked; }
    Q_INVOKABLE void setDisplayGroup(const QString& group, int state)
    {
        m_lastDisplayGroup = group;
        m_lastDisplayGroupState = state;
    }
    Q_INVOKABLE void setStatusMessage(const QString& message)
    {
        m_statusMessage = message;
        emit settingsChanged();
    }
    Q_INVOKABLE QString savedAccountKey() const { return {}; }
    Q_INVOKABLE bool saveAccountKey(const QString&) { return true; }

signals:
#ifdef HMIIOS_ENABLE_3D_TERRAIN
    void terrainRoadSourcesChanged();
    void terrainBuildingLabelsChanged();
#endif
    void settingsChanged();

private:
#ifdef HMIIOS_ENABLE_3D_TERRAIN
    TerrainRoadSources m_roadSources;
    TerrainBuildingLabels m_buildingLabels;
    int m_buildingLabelsRevision = 0;
    int m_buildingLabelQueries = 0;
#endif
#ifdef HMIIOS_TERRAIN_MAP_TEST
    QVariant m_mapContours;
#endif
    bool m_vsyncEnabled = true;
    QString m_statusMessage;
    QString m_lastDisplayGroup;
    int m_lastDisplayGroupState = -1;
};

static QQuickItem* findVisualItem(QQuickItem* parent, const QString& objectName)
{
    if (parent->objectName() == objectName)
    {
        return parent;
    }

    for (QQuickItem* child : parent->childItems())
    {
        if (QQuickItem* match = findVisualItem(child, objectName))
        {
            return match;
        }
    }
    return nullptr;
}

#ifdef HMIIOS_ENABLE_3D_TERRAIN
static bool terrainFitsCamera(QQuickItem* preview, const TerrainGeometry& geometry)
{
    auto* scene = preview->findChild<QObject*>(QStringLiteral("terrainPreviewView"));
    auto* camera = scene ? scene->property("camera").value<QObject*>() : nullptr;
    if (!camera || !geometry.mesh())
        return false;
    bool invertible = false;
    const QMatrix4x4 view = camera->property("sceneTransform").value<QMatrix4x4>().inverted(&invertible);
    QMatrix4x4 projection;
    if (preview->property("perspective").toBool())
        projection.perspective(camera->property("fieldOfView").toFloat(),
                               scene->property("width").toFloat() / scene->property("height").toFloat(),
                               camera->property("clipNear").toFloat(), camera->property("clipFar").toFloat());
    else
    {
        const float halfWidth =
            scene->property("width").toFloat() / camera->property("horizontalMagnification").toFloat() / 2;
        const float halfHeight =
            scene->property("height").toFloat() / camera->property("verticalMagnification").toFloat() / 2;
        projection.ortho(-halfWidth, halfWidth, -halfHeight, halfHeight, camera->property("clipNear").toFloat(),
                         camera->property("clipFar").toFloat());
    }
    if (!invertible)
        return false;
    for (const auto* surface :
         {static_cast<const QQuick3DGeometry*>(&geometry), static_cast<const QQuick3DGeometry*>(geometry.seaGeometry()),
          static_cast<const QQuick3DGeometry*>(geometry.inlandWaterGeometry())})
    {
        if (surface->vertexData().isEmpty())
            continue;
        const auto minimum = surface->boundsMin();
        const auto maximum = surface->boundsMax();
        for (float x : {minimum.x(), maximum.x()})
            for (float y : {minimum.y(), maximum.y()})
                for (float z : {minimum.z(), maximum.z()})
                {
                    const QVector4D clip = projection * view * QVector4D(x, y, z, 1);
                    if (!(clip.w() > 0) || !std::isfinite(clip.x()) || !std::isfinite(clip.y())
                        || !std::isfinite(clip.z()) || std::abs(clip.x() / clip.w()) > 1
                        || std::abs(clip.y() / clip.w()) > 1 || std::abs(clip.z() / clip.w()) > 1)
                        return false;
                    QVariant projected;
                    if (!QMetaObject::invokeMethod(preview, "projectPoint", Q_RETURN_ARG(QVariant, projected),
                                                   Q_ARG(QVariant, QVariant::fromValue(QVector3D(x, y, z)))))
                        return false;
                    const auto screen = projected.value<QVector3D>();
                    if (screen.x() < 0 || screen.x() > scene->property("width").toFloat() || screen.y() < 0
                        || screen.y() > scene->property("height").toFloat())
                    {
                        qCritical() << "Qt's actual projection clips terrain bounds" << screen
                                    << scene->property("width") << scene->property("height")
                                    << scene->property("effectiveTextureSize");
                        return false;
                    }
                }
    }
    return true;
}

static bool isFlatOceanTexture(const QByteArray& data)
{
    if (data.size() != 256 * 256 * 4 * int(sizeof(float)))
        return false;
    for (int i = 0; i < 256 * 256; ++i)
    {
        std::array<float, 4> pixel;
        std::memcpy(pixel.data(), data.constData() + i * 4 * sizeof(float), 4 * sizeof(float));
        if (pixel != std::array<float, 4>{0, 1, 0, 0})
            return false;
    }
    return true;
}

static bool testTerrainWater(QQuickWindow& window, QQuickItem* preview, MapViewModel& map, QObject* wavesMenu,
                             const std::function<QImage()>& capture, bool verifyCloseUp = true)
{
    Q_UNUSED(window);
    struct RestoreMask
    {
        MapViewModel& map;
        std::uint64_t mask;
        ~RestoreMask() { map.setDisplayMask(mask); }
    } restore{map, map.displayMask()};
    map.setDisplayMask(restore.mask & ~((1ULL << 24) | (1ULL << 25)));
    auto* animation = preview->findChild<OceanFftTexture*>(QStringLiteral("waterAnimation"));
    auto* terrain = preview->findChild<TerrainGeometry*>(QStringLiteral("terrainGeometry"));
    if (!animation || !terrain || !terrain->sceneMeshes().sea || !wavesMenu)
        return false;
    for (const auto* surface : {terrain->seaGeometry(), terrain->seaWireGeometry()})
    {
        if (surface->boundsMin().y() > -terrain->seaWaveHeightLimit()
            || surface->boundsMax().y() < terrain->seaWaveHeightLimit())
        {
            qCritical() << "Ocean bounds must contain displaced sea vertices";
            return false;
        }
    }
    for (const auto& pair : {std::pair{terrain->seaGeometry(), terrain->seaWireGeometry()},
                             std::pair{terrain->inlandWaterGeometry(), terrain->inlandWaterWireGeometry()}})
    {
        const auto triangles = pair.first->indexData();
        const auto lines = pair.second->indexData();
        if (pair.second->primitiveType() != QQuick3DGeometry::PrimitiveType::Lines
            || lines.size() != triangles.size() * 2 || pair.first->vertexData() != pair.second->vertexData())
        {
            qCritical() << "Water wireframe must use the rendered water mesh";
            return false;
        }
        for (qsizetype i = 0; i < triangles.size(); i += 3 * sizeof(std::uint32_t))
        {
            std::array<std::uint32_t, 3> triangle;
            std::array<std::uint32_t, 6> edges;
            std::memcpy(triangle.data(), triangles.constData() + i, sizeof(triangle));
            std::memcpy(edges.data(), lines.constData() + i * 2, sizeof(edges));
            if (edges
                != std::array<std::uint32_t, 6>{triangle[0], triangle[1], triangle[1], triangle[2], triangle[2],
                                                triangle[0]})
            {
                qCritical() << "Water wireframe must show the triangle edges";
                return false;
            }
        }
    }
    const auto& sea = *terrain->sceneMeshes().sea;
    QVector3D sample;
    double largestRadius = 0;
    for (size_t i = 0; i < sea.indices().size(); i += 3)
    {
        const auto a = sea.vertices()[sea.indices()[i]].position;
        const auto b = sea.vertices()[sea.indices()[i + 1]].position;
        const auto c = sea.vertices()[sea.indices()[i + 2]].position;
        const double perimeter = (b - a).length() + (c - b).length() + (a - c).length();
        const double radius = std::abs((double(b.x()) - a.x()) * (double(c.z()) - a.z())
                                       - (double(b.z()) - a.z()) * (double(c.x()) - a.x()))
                              / perimeter;
        if (radius > largestRadius)
        {
            largestRadius = radius;
            sample = (a + b + c) / 3;
        }
    }
    if (largestRadius < 10)
        return false;
    const auto seaVertices = terrain->seaGeometry()->vertexData();
    const auto seaIndices = terrain->seaGeometry()->indexData();
    const auto perspective = preview->property("perspective");
    animation->setProperty("running", false);
    preview->setProperty("perspective", false);
    preview->setProperty("cameraPitch", 60);
    preview->setProperty("zoomScale", 0.01);
    preview->setProperty("panOffset", QVariant::fromValue(sample - terrain->terrainCenter()));
    QTest::qWait(1000);
    if (terrain->seaGeometry()->vertexData() != seaVertices || terrain->seaGeometry()->indexData() != seaIndices)
    {
        qCritical() << "Camera movement must not create dense sea patches";
        return false;
    }
    const QImage solidWater = capture();
    preview->setProperty("wireframe", true);
    QTest::qWait(150);
    const QImage wireframe = capture();
    int wirePixels = 0;
    for (int y = wireframe.height() / 2 - 100; y < wireframe.height() / 2 + 100; ++y)
        for (int x = wireframe.width() / 2 - 100; x < wireframe.width() / 2 + 100; ++x)
        {
            const QColor color = wireframe.pixelColor(x, y);
            const QColor solid = solidWater.pixelColor(x, y);
            wirePixels += color.blue() > 120 && color.green() > 100 && color.green() > color.red() * 1.3
                          && color.green() > solid.green() + 40;
        }
    if (wirePixels < 20)
    {
        qCritical() << "Water wireframe must visibly render triangle edges" << wirePixels;
        return false;
    }
    preview->setProperty("wireframe", false);
    preview->setProperty("zoomScale", 0.08);
    preview->setProperty("seaOpacity", 0.0);
    QTest::qWait(150);
    const QImage empty = capture();
    preview->setProperty("seaOpacity", 0.5);
    QTest::qWait(100);
    const QImage half = capture();
    preview->setProperty("seaOpacity", 1.0);
    QTest::qWait(100);
    const QImage before = capture();
    int blendedPixels = 0;
    for (int y = before.height() / 2 - 50; y < before.height() / 2 + 50; ++y)
        for (int x = before.width() / 2 - 50; x < before.width() / 2 + 50; ++x)
        {
            const QColor a = empty.pixelColor(x, y), b = half.pixelColor(x, y), c = before.pixelColor(x, y);
            if (c.blue() - a.blue() > 10 && b.blue() > a.blue() && b.blue() < c.blue())
                ++blendedPixels;
        }
    if (blendedPixels < 100)
    {
        qCritical() << "The FFT sea material must retain blended opacity" << blendedPixels;
        return false;
    }
    animation->setProperty("running", true);
    if (!QTest::qWaitFor([&] { return animation->ready() || !animation->errorString().isEmpty(); }, 15000))
    {
        qCritical() << "Ocean FFT did not start";
        return false;
    }
    if (animation->ready())
    {
        if (!QMetaObject::invokeMethod(wavesMenu, "click") || animation->wavesEnabled() || animation->ready()
            || !isFlatOceanTexture(animation->textureData()))
        {
            qCritical() << "Disabling sea waves must show flat water";
            return false;
        }
        QTest::qWait(250);
        if (!isFlatOceanTexture(animation->textureData()) || !QMetaObject::invokeMethod(wavesMenu, "click")
            || !animation->wavesEnabled()
            || !QTest::qWaitFor([&] { return animation->ready() || !animation->errorString().isEmpty(); }, 15000)
            || !animation->ready())
        {
            qCritical() << "Re-enabling sea waves must resume FFT frames";
            return false;
        }
        if (verifyCloseUp)
        {
            auto* seaMaterial = preview->findChild<QObject*>(QStringLiteral("terrainSeaMaterial"));
            if (!seaMaterial)
                return false;
            const QVariant originalWaveStrength = seaMaterial->property("waveStrength");
            const QVariant originalShadingStrength = seaMaterial->property("waveShadingStrength");
            animation->setRunning(false);
            preview->setProperty("zoomScale", 0.001);
            preview->setProperty("cameraPitch", 20);
            preview->setProperty("wireframe", true);
            preview->setProperty("seaOpacity", 0.0);
            QTest::qWait(250);
            const auto vertices = terrain->seaGeometry()->vertexData();
            const auto frozenTexture = animation->textureData();
            const auto frozenDisplacement = animation->displacementTexture()->textureData();
            if (isFlatOceanTexture(frozenTexture))
                return false;
            seaMaterial->setProperty("waveStrength", 0.0);
            animation->displacementTexture()->setTextureData(QByteArray(frozenDisplacement.size(), '\0'));
            animation->displacementTexture()->update();
            QTest::qWait(150);
            const QImage flatWire = capture();
            seaMaterial->setProperty("waveStrength", 8.0);
            QTest::qWait(150);
            const QImage displacedWire = capture();
            int displacedPixels = 0;
            const auto isWire = [](const QColor& color) {
                return color.blue() > 120 && color.green() > 100 && color.green() > color.red() * 1.3;
            };
            for (int y = flatWire.height() / 2 - 90; y < flatWire.height() / 2 + 10; ++y)
                for (int x = flatWire.width() / 2 - 90; x < flatWire.width() / 2 + 90; ++x)
                    displacedPixels += isWire(flatWire.pixelColor(x, y)) != isWire(displacedWire.pixelColor(x, y));
            if (vertices != terrain->seaGeometry()->vertexData() || frozenTexture != animation->textureData()
                || displacedPixels < 100)
            {
                qCritical() << "FFT heights must visibly displace water vertices" << displacedPixels;
                return false;
            }
            animation->displacementTexture()->setTextureData(frozenDisplacement);
            animation->displacementTexture()->update();
            QTest::qWait(150);
            const QImage choppyWire = capture();
            int horizontalPixels = 0;
            for (int y = displacedWire.height() / 2 - 90; y < displacedWire.height() / 2 + 10; ++y)
                for (int x = displacedWire.width() / 2 - 90; x < displacedWire.width() / 2 + 90; ++x)
                    horizontalPixels += isWire(displacedWire.pixelColor(x, y)) != isWire(choppyWire.pixelColor(x, y));
            if (horizontalPixels < 100 || vertices != terrain->seaGeometry()->vertexData()
                || frozenTexture != animation->textureData()
                || frozenDisplacement != animation->displacementTexture()->textureData())
            {
                qCritical() << "FFT horizontal displacement must move wireframe vertices" << horizontalPixels;
                return false;
            }
            QByteArray lowWaves(frozenTexture.size(), '\0');
            QByteArray highWaves(frozenTexture.size(), '\0');
            for (int i = 0; i < 256 * 256; ++i)
            {
                const std::array<float, 4> low{0.0f, 1.0f, 0.0f, 0.025f};
                const std::array<float, 4> high{0.0f, 1.0f, 0.0f, 0.075f};
                std::memcpy(lowWaves.data() + i * sizeof(low), low.data(), sizeof(low));
                std::memcpy(highWaves.data() + i * sizeof(high), high.data(), sizeof(high));
            }
            seaMaterial->setProperty("waveStrength", 80.0);
            animation->displacementTexture()->setTextureData(QByteArray(frozenDisplacement.size(), '\0'));
            animation->displacementTexture()->update();
            animation->setTextureData(lowWaves);
            animation->update();
            QTest::qWait(150);
            const QImage lowWire = capture();
            animation->setTextureData(highWaves);
            animation->update();
            QTest::qWait(150);
            const QImage highWire = capture();
            int heightPixels = 0;
            for (int y = lowWire.height() / 2 - 90; y < lowWire.height() / 2 + 10; ++y)
                for (int x = lowWire.width() / 2 - 90; x < lowWire.width() / 2 + 90; ++x)
                    heightPixels += isWire(lowWire.pixelColor(x, y)) != isWire(highWire.pixelColor(x, y));
            if (heightPixels < 100)
            {
                qCritical() << "Ocean vertices must respond to heights above one metre" << heightPixels;
                return false;
            }
            animation->displacementTexture()->setTextureData(frozenDisplacement);
            animation->displacementTexture()->update();
            QByteArray flatShading(frozenTexture.size(), '\0');
            QByteArray waveShading(frozenTexture.size(), '\0');
            for (int y = 0; y < 256; ++y)
                for (int x = 0; x < 256; ++x)
                {
                    const std::array<float, 4> flat{0.0f, 1.0f, 0.0f, 0.0f};
                    const std::array<float, 4> wave{0.0f, 1.0f, 0.0f,
                                                    0.1f * float(std::sin(x * 2.0 * 3.141592653589793 / 8.0))};
                    const int offset = (y * 256 + x) * int(sizeof(flat));
                    std::memcpy(flatShading.data() + offset, flat.data(), sizeof(flat));
                    std::memcpy(waveShading.data() + offset, wave.data(), sizeof(wave));
                }
            seaMaterial->setProperty("waveStrength", 0.0);
            seaMaterial->setProperty("waveShadingStrength", 32.0);
            preview->setProperty("wireframe", false);
            preview->setProperty("seaOpacity", 1.0);
            animation->setTextureData(flatShading);
            animation->update();
            QTest::qWait(150);
            const QImage flatSurface = capture();
            animation->setTextureData(waveShading);
            animation->update();
            QTest::qWait(150);
            const QImage waveSurface = capture();
            int shadedPixels = 0;
            for (int y = flatSurface.height() / 2 - 90; y < flatSurface.height() / 2 + 10; ++y)
                for (int x = flatSurface.width() / 2 - 90; x < flatSurface.width() / 2 + 90; ++x)
                {
                    const QColor a = flatSurface.pixelColor(x, y), b = waveSurface.pixelColor(x, y);
                    shadedPixels += std::abs(a.green() - b.green()) + std::abs(a.blue() - b.blue()) > 4;
                }
            if (shadedPixels < 100)
            {
                qCritical() << "Wave height must shade water independently of vertex displacement" << shadedPixels;
                return false;
            }
            const QVariant originalTileSize = seaMaterial->property("waveTileSize");
            seaMaterial->setProperty("waveTileSize", originalTileSize.toDouble() * 0.5);
            QTest::qWait(150);
            const QImage smallerWaves = capture();
            int scaledPixels = 0;
            for (int y = waveSurface.height() / 2 - 90; y < waveSurface.height() / 2 + 10; ++y)
                for (int x = waveSurface.width() / 2 - 90; x < waveSurface.width() / 2 + 90; ++x)
                {
                    const QColor a = waveSurface.pixelColor(x, y), b = smallerWaves.pixelColor(x, y);
                    scaledPixels += std::abs(a.green() - b.green()) + std::abs(a.blue() - b.blue()) > 4;
                }
            if (scaledPixels < 100)
            {
                qCritical() << "Ocean tile size must change the visible wave scale" << scaledPixels;
                return false;
            }
            auto* light = preview->findChild<QObject*>(QStringLiteral("terrainSunLight"));
            if (!light)
                return false;
            const QVariant originalLightRotation = light->property("eulerRotation");
            const QVariant originalLightBrightness = light->property("brightness");
            preview->setProperty("cameraPitch", 5);
            animation->setTextureData(flatShading);
            animation->update();
            const float yaw = float(preview->property("cameraYaw").toDouble());
            light->setProperty("eulerRotation", QVariant::fromValue(QVector3D(-5, yaw + 180, 0)));
            QTest::qWait(150);
            const QImage reflectedLight = capture();
            QByteArray slopedWaves(frozenTexture.size(), '\0');
            for (int y = 0; y < 256; ++y)
                for (int x = 0; x < 256; ++x)
                {
                    const std::array<float, 4> wave{0.15f * float(std::sin(x * 2.0 * 3.141592653589793 / 16.0)), 1.0f,
                                                    0.0f, 0.0f};
                    std::memcpy(slopedWaves.data() + (y * 256 + x) * int(sizeof(wave)), wave.data(), sizeof(wave));
                }
            animation->setTextureData(slopedWaves);
            animation->update();
            QTest::qWait(150);
            const QImage reflectedWaves = capture();
            animation->setTextureData(flatShading);
            animation->update();
            light->setProperty("eulerRotation", QVariant::fromValue(QVector3D(-5, yaw, 0)));
            QTest::qWait(150);
            const QImage awayFromReflection = capture();
            light->setProperty("brightness", 0.0);
            QTest::qWait(150);
            const QImage lightOff = capture();
            light->setProperty("brightness", originalLightBrightness);
            light->setProperty("eulerRotation", originalLightRotation);
            // The displacement checks that follow expect this pitch.
            preview->setProperty("cameraPitch", 20);
            int reflectedPixels = 0;
            int waveReflectionPixels = 0;
            for (int y = reflectedLight.height() / 2 - 90; y < reflectedLight.height() / 2 + 10; ++y)
                for (int x = reflectedLight.width() / 2 - 90; x < reflectedLight.width() / 2 + 90; ++x)
                {
                    const int reflected = reflectedLight.pixelColor(x, y).red();
                    reflectedPixels += reflected > awayFromReflection.pixelColor(x, y).red() + 8
                                       && reflected > lightOff.pixelColor(x, y).red() + 8;
                    waveReflectionPixels += std::abs(reflected - reflectedWaves.pixelColor(x, y).red()) > 8;
                }
            if (reflectedPixels < 100 || waveReflectionPixels < 100)
            {
                qCritical() << "Sea waves must reflect the scene light in the viewing direction" << reflectedPixels
                            << waveReflectionPixels;
                return false;
            }
            seaMaterial->setProperty("waveTileSize", originalTileSize);
            seaMaterial->setProperty("waveShadingStrength", originalShadingStrength);
            animation->setTextureData(frozenTexture);
            animation->update();
            seaMaterial->setProperty("waveStrength", 8.0);
            preview->setProperty("wireframe", true);
            preview->setProperty("seaOpacity", 0.0);
            animation->setRunning(true);
            QTest::qWait(1200);
            if (!QTest::qWaitFor([&] { return animation->textureData() != frozenTexture; }, 5000))
            {
                qCritical() << "FFT texture did not advance while wireframe was visible";
                return false;
            }
            const QImage animatedWire = capture();
            int movingWirePixels = 0;
            for (int y = displacedWire.height() / 2 - 90; y < displacedWire.height() / 2 + 10; ++y)
                for (int x = displacedWire.width() / 2 - 90; x < displacedWire.width() / 2 + 90; ++x)
                    movingWirePixels += isWire(choppyWire.pixelColor(x, y)) != isWire(animatedWire.pixelColor(x, y));
            if (vertices != terrain->seaGeometry()->vertexData() || movingWirePixels < 100)
            {
                qCritical() << "FFT must animate water wireframe vertices" << movingWirePixels;
                return false;
            }
            seaMaterial->setProperty("waveStrength", originalWaveStrength);
            preview->setProperty("wireframe", false);
            preview->setProperty("cameraPitch", 60);
            preview->setProperty("seaOpacity", 1.0);
        }
        for (const auto& view : {std::pair{0.08, false}, std::pair{0.03, true}})
        {
            preview->setProperty("zoomScale", view.first);
            preview->setProperty("perspective", view.second);
            QTest::qWait(200);
            const QImage first = capture();
            const auto firstTexture = animation->textureData();
            QTest::qWait(1200);
            if (!QTest::qWaitFor([&] { return animation->textureData() != firstTexture; }, 5000))
            {
                qCritical() << "FFT texture did not advance after resuming";
                return false;
            }
            const QImage second = capture();
            int motion = 0;
            const int centerX = first.width() / 2, centerY = first.height() / 2;
            for (int y = centerY - 65; y < centerY + 20; ++y)
                for (int x = centerX - 100; x < centerX + 100; ++x)
                {
                    const QColor a = first.pixelColor(x, y), b = second.pixelColor(x, y);
                    motion +=
                        std::abs(a.red() - b.red()) + std::abs(a.green() - b.green()) + std::abs(a.blue() - b.blue())
                        > 8;
                }
            if (motion < 100)
            {
                qCritical() << "FFT waves must visibly animate" << view.first << view.second << motion;
                return false;
            }
        }
    }
    else if (!animation->errorString().contains(QStringLiteral("OpenGL 4.3")))
    {
        qCritical() << "Unexpected ocean FFT failure:" << animation->errorString();
        return false;
    }
    preview->setProperty("seaOpacity", 0.92);
    QMetaObject::invokeMethod(preview, "resetCamera");
    preview->setProperty("perspective", perspective);
    return true;
}

static bool testTerrainRoads(QQuickItem* preview, MapViewModel& map, const std::function<QImage()>& capture)
{
    auto* road = preview->findChild<TerrainRoadGeometry*>(QStringLiteral("terrainRoadGeometry_main"));
    auto* material = preview->findChild<QObject*>(QStringLiteral("terrainRoadMaterial_main"));
    auto* animation = preview->findChild<QObject*>(QStringLiteral("waterAnimation"));
    if (!road || !material || !animation || material->property("baseColor").value<QColor>().alpha() != 128)
    {
        qCritical() << "The main road model must use the existing translucent layer color";
        return false;
    }
    animation->setProperty("running", false);
    map.setDisplayLayer(4096, true);
    if (!QTest::qWaitFor([&] { return !road->busy() && road->generationCount() == 1; }, 20000)
        || road->vertexData().isEmpty() || road->indexData().isEmpty())
    {
        qCritical() << "Enabling main roads must produce retained draped geometry" << road->errorString();
        return false;
    }
    const QByteArray vertices = road->vertexData();
    const QByteArray indices = road->indexData();
    auto* terrain = preview->findChild<TerrainGeometry*>(QStringLiteral("terrainGeometry"));
    if (!terrain)
        return false;
    const auto center = terrain->terrainCenter();
    QVector3D closest;
    double bestDistance = std::numeric_limits<double>::max();
    for (qsizetype i = 0; i + 6 * qsizetype(sizeof(float)) <= vertices.size(); i += 6 * sizeof(float))
    {
        float packed[6];
        std::memcpy(packed, vertices.constData() + i, sizeof(packed));
        const double distance = std::hypot(double(packed[0]) - center.x(), double(packed[2]) - center.z());
        if (distance < bestDistance)
        {
            bestDistance = distance;
            closest = QVector3D(packed[0] - center.x(), 0, packed[2] - center.z());
        }
    }
    preview->setProperty("zoomScale", 0.1);
    preview->setProperty("panOffset", QVariant::fromValue(closest));
    map.setDisplayLayer(4096, false);
    QTest::qWait(100);
    const QImage withoutRoad = capture();
    map.setDisplayLayer(4096, true);
    QTest::qWait(100);
    const QImage withRoad = capture();
    int changed = 0;
    for (int y = 0; y < withRoad.height(); ++y)
        for (int x = 0; x < withRoad.width(); ++x)
            changed += withRoad.pixel(x, y) != withoutRoad.pixel(x, y);
    if (changed < 10)
    {
        qCritical() << "Enabling main roads must visibly render the road" << changed;
        return false;
    }
    preview->setProperty("cameraYaw", 55);
    QTest::qWait(100);
    capture();
    if (road->generationCount() != 1 || road->vertexData() != vertices || road->indexData() != indices)
    {
        qCritical() << "Camera motion must not rebuild road geometry";
        return false;
    }
    map.setDisplayLayer(4096, false);
    QTest::qWait(50);
    map.setDisplayLayer(4096, true);
    QTest::qWait(100);
    if (road->busy() || road->generationCount() != 1 || road->vertexData() != vertices)
    {
        qCritical() << "Road visibility changes must reuse the retained mesh";
        return false;
    }
    const auto originalSources = road->sources().value<TerrainRoadSources>();
    auto otherLayerSources = originalSources;
    otherLayerSources.minorRoads = std::make_shared<const LayerGeometry>();
    road->setSources(QVariant::fromValue(otherLayerSources));
    if (road->busy() || road->generationCount() != 1)
    {
        qCritical() << "Unrelated road snapshots must not rebuild this layer";
        return false;
    }
    auto changedRoads = std::make_shared<LayerGeometry>(*originalSources.mainRoads);
    changedRoads->vertices.front().x += 10;
    auto updatedSources = otherLayerSources;
    updatedSources.mainRoads = changedRoads;
    road->setSources(QVariant::fromValue(updatedSources));
    auto latestRoads = std::make_shared<LayerGeometry>(*changedRoads);
    latestRoads->vertices.front().x += 10;
    updatedSources.mainRoads = latestRoads;
    road->setSources(QVariant::fromValue(updatedSources));
    if (!QTest::qWaitFor([&] { return !road->busy() && road->generationCount() == 2; }, 20000)
        || road->vertexData() == vertices)
    {
        qCritical() << "Road generation must publish the latest snapshot" << road->errorString();
        return false;
    }
    map.setDisplayLayer(4096, false);
    road->setSources(QVariant::fromValue(originalSources));
    QMetaObject::invokeMethod(preview, "resetCamera");
    animation->setProperty("running", true);
    QTest::qWait(100);
    return true;
}

static bool testTerrainAeroways(QQuickItem* preview, MapViewModel& map, const std::function<QImage()>& capture)
{
    constexpr std::uint64_t aerowayMask = 1ULL << 18;
    const auto originalMask = map.displayMask();
    auto* road = preview->findChild<TerrainRoadGeometry*>(QStringLiteral("terrainRoadGeometry_aeroway"));
    auto* model = preview->findChild<QObject*>(QStringLiteral("terrainRoadModel_aeroway"));
    auto* material = preview->findChild<QObject*>(QStringLiteral("terrainRoadMaterial_aeroway"));
    auto* terrain = preview->findChild<TerrainGeometry*>(QStringLiteral("terrainGeometry"));
    auto* animation = preview->findChild<QObject*>(QStringLiteral("waterAnimation"));
    if (!road || !model || !material || !terrain || !animation
        || material->property("baseColor").value<QColor>() != QColor::fromRgbF(0.1, 0.1, 0.2, 0.1))
    {
        qCritical() << "Aeroways must use the existing 2D layer color";
        return false;
    }
    animation->setProperty("running", false);
    map.setDisplayLayer(aerowayMask, true);
    if (!QTest::qWaitFor([&] { return !road->busy() && road->generationCount() > 0; }, 30000)
        || road->vertexData().isEmpty() || road->indexData().isEmpty() || !model->property("visible").toBool())
    {
        qCritical() << "Enabled aeroways must produce visible draped geometry" << road->errorString();
        return false;
    }
    const int generation = road->generationCount();
    const QByteArray vertices = road->vertexData();
    const QByteArray indices = road->indexData();
    const auto center = terrain->terrainCenter();
    QVector3D closest;
    double best = std::numeric_limits<double>::max();
    for (qsizetype i = 0; i + 6 * qsizetype(sizeof(float)) <= vertices.size(); i += 6 * sizeof(float))
    {
        float packed[6];
        std::memcpy(packed, vertices.constData() + i, sizeof(packed));
        const double distance = std::hypot(double(packed[0]) - center.x(), double(packed[2]) - center.z());
        if (distance < best)
        {
            best = distance;
            closest = QVector3D(packed[0], packed[1], packed[2]);
        }
    }
    const auto surfaceIndex = buildTerrainSurfaceIndex(terrain->sceneMeshes());
    const auto surfaceHeight = terrainSurfaceHeight(*surfaceIndex, closest.x(), closest.z());
    if (!surfaceHeight || std::abs(closest.y() - *surfaceHeight - 3.0f) > 0.001f)
    {
        qCritical() << "Aeroways must be draped above the terrain";
        return false;
    }
    preview->setProperty("zoomScale", 0.01);
    preview->setProperty("panOffset", QVariant::fromValue(closest - center));
    map.setDisplayLayer(aerowayMask, false);
    QTest::qWait(150);
    const QImage withoutAeroways = capture();
    map.setDisplayLayer(aerowayMask, true);
    QTest::qWait(150);
    const QImage withAeroways = capture();
    int changedPixels = 0;
    for (int y = 0; y < withAeroways.height(); ++y)
        for (int x = 0; x < withAeroways.width(); ++x)
            changedPixels += withAeroways.pixel(x, y) != withoutAeroways.pixel(x, y);
    if (changedPixels < 5 || road->busy() || road->generationCount() != generation || road->vertexData() != vertices
        || road->indexData() != indices)
    {
        qCritical() << "Aeroway visibility must render and reuse its mesh" << changedPixels;
        return false;
    }

    const auto originalSources = road->sources().value<TerrainRoadSources>();
    auto updated = originalSources;
    updated.busRoutes = std::make_shared<const QList<BusRoute>>();
    road->setSources(QVariant::fromValue(updated));
    if (road->busy() || road->generationCount() != generation)
    {
        qCritical() << "Bus updates must not regenerate aeroways";
        return false;
    }
    auto shifted = std::make_shared<LayerGeometry>(*originalSources.airWays);
    for (auto& vertex : shifted->vertices)
        vertex.x += 100;
    updated.airWays = shifted;
    road->setSources(QVariant::fromValue(updated));
    if (!QTest::qWaitFor([&] { return !road->busy() && road->generationCount() > generation; }, 30000)
        || road->vertexData() == vertices)
    {
        qCritical() << "An updated aeroway snapshot must replace the draped mesh";
        return false;
    }
    const int updatedGeneration = road->generationCount();
    road->setSources(QVariant::fromValue(originalSources));
    if (!QTest::qWaitFor([&] { return !road->busy() && road->generationCount() > updatedGeneration; }, 30000)
        || road->vertexData() != vertices)
    {
        qCritical() << "Restoring aeroways must restore their geometry";
        return false;
    }
    map.setDisplayMask(originalMask);
    QMetaObject::invokeMethod(preview, "resetCamera");
    animation->setProperty("running", true);
    return true;
}

static QQuickItem* terrainLabel(QQuickItem* parent, const QString& name)
{
    if (parent->objectName() == name)
        return parent;
    for (auto* child : parent->childItems())
        if (auto* label = terrainLabel(child, name))
            return label;
    return nullptr;
}

static bool testTerrainLabelProjection(QQuickItem* preview, QQuickItem* label, const std::function<QImage()>& capture)
{
    const auto originalYaw = preview->property("cameraYaw");
    const auto originalPitch = preview->property("cameraPitch");
    const auto originalZoom = preview->property("zoomScale");
    const auto originalPan = preview->property("panOffset");
    const auto originalPerspective = preview->property("perspective");
    const auto originalSize = preview->window()->size();
    auto* root = preview;
    while (root->parentItem() && root->parentItem() != preview->window()->contentItem())
        root = root->parentItem();
    const auto originalRootSize = root->size();
    const auto matchesProjection = [&] {
        QVariant result;
        if (!QMetaObject::invokeMethod(preview, "projectPoint", Q_RETURN_ARG(QVariant, result),
                                       Q_ARG(QVariant, label->property("worldPosition"))))
            return false;
        const auto expected = result.value<QVector3D>();
        const auto actual = label->property("screenPosition").value<QVector3D>();
        return (actual - expected).length() < 0.75f && std::abs(label->x() - expected.x() - 10) < 0.75
               && std::abs(label->y() - expected.y() - label->property("verticalOffset").toDouble()) < 0.75
               && QQmlProperty(label, QStringLiteral("font.pixelSize")).read().toInt() == 12;
    };
    const auto check = [&] {
        QTest::qWait(100);
        capture();
        if (!QTest::qWaitFor(matchesProjection, 3000) || !label->isVisible())
        {
            qCritical() << "Terrain labels must follow the camera's actual projection" << label->objectName()
                        << label->property("screenPosition");
            return false;
        }
        return true;
    };
    const double halfHeight = preview->property("halfHeight").toDouble();
    preview->setProperty("panOffset", QVariant::fromValue(originalPan.value<QVector3D>()
                                                          + QVector3D(halfHeight * 0.15, 0, halfHeight * 0.1)));
    if (!check())
        return false;
    auto previous = label->property("screenPosition").value<QVector3D>();
    for (const auto& change : {std::pair{"cameraYaw", QVariant(originalYaw.toDouble() + 30)},
                               std::pair{"cameraPitch", QVariant(originalPitch.toDouble() + 15)},
                               std::pair{"zoomScale", QVariant(originalZoom.toDouble() * 0.8)},
                               std::pair{"perspective", QVariant(!originalPerspective.toBool())}})
    {
        preview->setProperty(change.first, change.second);
        if (!check())
            return false;
        if ((label->property("screenPosition").value<QVector3D>() - previous).length() < 0.1f)
        {
            qCritical() << "Camera changes must move an off-centre label" << label->objectName() << change.first
                        << previous << label->property("screenPosition");
            return false;
        }
        previous = label->property("screenPosition").value<QVector3D>();
    }
    preview->window()->resize(originalSize + QSize(64, 32));
    root->setSize(originalRootSize + QSizeF(64, 32));
    if (!check())
        return false;
    if ((label->property("screenPosition").value<QVector3D>() - previous).length() < 1)
    {
        qCritical() << "Resizing must update terrain label projection" << label->objectName();
        return false;
    }
    preview->window()->resize(originalSize);
    root->setSize(originalRootSize);
    preview->setProperty("cameraYaw", originalYaw);
    preview->setProperty("cameraPitch", originalPitch);
    preview->setProperty("zoomScale", originalZoom);
    preview->setProperty("perspective", originalPerspective);
    preview->setProperty("panOffset", originalPan);
    if (!check())
        return false;
    const auto start = label->mapToScene(QPointF(4, label->height() / 2));
    const auto mouse = [&](QEvent::Type type, const QPointF& point, Qt::MouseButton button, Qt::MouseButtons buttons) {
        QMouseEvent event(type, point, preview->window()->mapToGlobal(point.toPoint()), button, buttons,
                          Qt::NoModifier);
        QCoreApplication::sendEvent(preview->window(), &event);
    };
    mouse(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, start + QPointF(20, 10), Qt::NoButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, start + QPointF(20, 10), Qt::LeftButton, Qt::NoButton);
    preview->setProperty("slideSpeed", 0);
    if ((preview->property("panOffset").value<QVector3D>() - originalPan.value<QVector3D>()).length() < 0.1f
        || preview->property("cameraYaw") != originalYaw || preview->property("cameraPitch") != originalPitch)
    {
        qCritical() << "Dragging over a terrain label must still pan the map" << label->objectName();
        return false;
    }
    preview->setProperty("panOffset", originalPan);
    if (!check())
        return false;
    auto* camera =
        preview->findChild<QObject*>(originalPerspective.toBool() ? QStringLiteral("terrainPerspectiveCamera")
                                                                  : QStringLiteral("terrainOrthographicCamera"));
    const auto direction =
        camera->property("scenePosition").value<QVector3D>() - preview->property("cameraTarget").value<QVector3D>();
    preview->setProperty("panOffset", QVariant::fromValue(originalPan.value<QVector3D>() - direction * 2));
    QTest::qWait(100);
    capture();
    if (!QTest::qWaitFor([&] { return !label->isVisible(); }, 3000))
    {
        qCritical() << "Terrain labels behind the camera must be hidden";
        return false;
    }
    preview->setProperty("panOffset",
                         QVariant::fromValue(originalPan.value<QVector3D>() + QVector3D(halfHeight * 8, 0, 0)));
    QTest::qWait(100);
    capture();
    if (!QTest::qWaitFor([&] { return !label->isVisible(); }, 3000))
    {
        qCritical() << "Terrain labels outside the viewport must be hidden";
        return false;
    }
    preview->setProperty("panOffset", originalPan);
    return check();
}

static bool testTerrainBuses(QQuickItem* preview, MapViewModel& map, TestBusService& buses,
                             const std::function<QImage()>& capture)
{
    constexpr std::uint64_t busMask = 1ULL << 38;
    constexpr std::uint64_t labelMask = 1ULL << 39;
    const auto originalMask = map.displayMask();
    const auto originalArrivals = buses.arrivals();
    auto* terrain = preview->findChild<TerrainGeometry*>(QStringLiteral("terrainGeometry"));
    auto* animation = preview->findChild<QObject*>(QStringLiteral("waterAnimation"));
    if (!terrain || !animation)
        return false;
    const auto originalMesh = terrain->mesh();
    animation->setProperty("running", false);
    QVector3D sample;
    double largestArea = 0;
    for (size_t i = 0; i < originalMesh->indices().size(); i += 3)
    {
        const auto& a = originalMesh->vertices()[originalMesh->indices()[i]].position;
        const auto& b = originalMesh->vertices()[originalMesh->indices()[i + 1]].position;
        const auto& c = originalMesh->vertices()[originalMesh->indices()[i + 2]].position;
        const double area = std::abs((double(b.x()) - a.x()) * (double(c.z()) - a.z())
                                     - (double(b.z()) - a.z()) * (double(c.x()) - a.x()));
        if (area > largestArea)
        {
            largestArea = area;
            sample = (a + b + c) / 3;
        }
    }
    const auto hit = terrain->pickRay({sample.x(), 100000, sample.z()}, {0, -1, 0}, 200000);
    if (!hit.value(QStringLiteral("hit")).toBool())
        return false;
    const auto ground = hit.value(QStringLiteral("worldPosition")).value<QVector3D>();
    preview->setProperty("zoomScale", 0.0025);
    preview->setProperty("panOffset", QVariant::fromValue(ground - terrain->terrainCenter()));
    QVariantMap vehicle{{QStringLiteral("latitude"), hit.value(QStringLiteral("latitude"))},
                        {QStringLiteral("longitude"), hit.value(QStringLiteral("longitude"))},
                        {QStringLiteral("heading"), 0},
                        {QStringLiteral("estimatedArrival"), QString()}};
    auto second = vehicle, third = vehicle;
    second[QStringLiteral("estimatedArrival")] =
        QDateTime::currentDateTime().addSecs(8 * 60 + 30).toString(Qt::ISODate);
    second[QStringLiteral("load")] = QStringLiteral("LSD");
    second[QStringLiteral("type")] = QStringLiteral("DD");
    third[QStringLiteral("estimatedArrival")] = QStringLiteral("2000-01-01T00:00:00Z");
    second[QStringLiteral("longitude")] = vehicle.value(QStringLiteral("longitude")).toDouble() + 0.001;
    third[QStringLiteral("longitude")] = vehicle.value(QStringLiteral("longitude")).toDouble() - 0.001;
    QVariantMap service{{QStringLiteral("serviceNo"), QStringLiteral("10")},
                        {QStringLiteral("nextBus"), vehicle},
                        {QStringLiteral("nextBus2"), second},
                        {QStringLiteral("nextBus3"), third}};
    const QVariantMap missingBus{{QStringLiteral("latitude"), 0},
                                 {QStringLiteral("longitude"), 0},
                                 {QStringLiteral("estimatedArrival"), QString()}};
    const QVariantMap unavailable{{QStringLiteral("serviceNo"), QStringLiteral("20")},
                                  {QStringLiteral("nextBus"), missingBus},
                                  {QStringLiteral("nextBus2"), missingBus},
                                  {QStringLiteral("nextBus3"), missingBus}};
    map.setDisplayLayer(busMask, false);
    map.setDisplayLayer(labelMask, false);
    map.setDisplayLayer(1ULL << 5, true);
    buses.setArrivals({service, unavailable});
    QTest::qWait(150);
    const QImage withoutBus = capture();
    if (preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus")))
    {
        qCritical() << "A low display-mask bit must not enable the 64-bit Bus Tracks layer";
        return false;
    }
    map.setDisplayLayer(busMask, true);
    if (!QTest::qWaitFor(
            [&] {
                return preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus"))
                       && preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus2"))
                       && preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus3"));
            },
            3000))
    {
        qCritical() << "All three arriving bus slots must create terrain markers";
        return false;
    }
    auto* marker = preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus"));
    const double radius = preview->property("frameRadius").toDouble();
    const double branchZoom = std::pow(12.0 / (radius * 0.004), 2);
    for (double zoom : {branchZoom * 0.25, branchZoom * 4.0, 0.0025})
    {
        preview->setProperty("zoomScale", zoom);
        const double expectedScale = 2 * std::max(12.0, radius * std::sqrt(zoom) * 0.004) / 12;
        const auto scale = marker->property("scale").value<QVector3D>();
        if (std::abs(scale.x() - expectedScale) > expectedScale * 1e-5
            || std::abs(scale.y() - expectedScale) > expectedScale * 1e-5
            || std::abs(scale.z() - expectedScale) > expectedScale * 1e-5)
        {
            qCritical() << "Every bus dimension must double at both size branches" << zoom << scale << expectedScale;
            return false;
        }
    }
    const auto position = marker->property("position").value<QVector3D>();
    if (!marker->property("visible").toBool() || !marker->findChild<QObject*>(QStringLiteral("busBody"))
        || std::abs(position.y() - ground.y() - 2) > 0.1
        || preview->findChild<QObject*>(QStringLiteral("terrainBus_20_nextBus"))
        || terrain->groundPosition(std::numeric_limits<double>::quiet_NaN(), 0)
               .value(QStringLiteral("visible"))
               .toBool())
    {
        qCritical() << "Bus models must sit on the retained terrain and omit unavailable coordinates" << position
                    << ground;
        return false;
    }
    QTest::qWait(150);
    const QImage withBus = capture();
    int busPixels = 0;
    for (int y = 0; y < withBus.height(); ++y)
        for (int x = 0; x < withBus.width(); ++x)
            busPixels += withBus.pixel(x, y) != withoutBus.pixel(x, y);
    if (busPixels < 10)
    {
        qCritical() << "Enabled Bus Tracks must visibly render on terrain" << busPixels;
        return false;
    }
    if (terrainLabel(preview, QStringLiteral("terrainBusLabel_10_nextBus")))
        return false;
    map.setDisplayLayer(labelMask, true);
    if (!QTest::qWaitFor(
            [&] {
                auto* label = terrainLabel(preview, QStringLiteral("terrainBusLabel_10_nextBus"));
                auto* secondLabel = terrainLabel(preview, QStringLiteral("terrainBusLabel_10_nextBus2"));
                auto* thirdLabel = terrainLabel(preview, QStringLiteral("terrainBusLabel_10_nextBus3"));
                return label && label->isVisible()
                       && label->property("text").toString() == QStringLiteral("Svc 10 (Next)\nArr [SEA,SD]")
                       && secondLabel
                       && secondLabel->property("text").toString() == QStringLiteral("Svc 10 (2nd)\n8m [LSD,DD]")
                       && thirdLabel
                       && thirdLabel->property("text").toString() == QStringLiteral("Svc 10 (3rd)\n0m [SEA,SD]")
                       && !terrainLabel(preview, QStringLiteral("terrainBusLabel_20_nextBus"));
            },
            3000))
    {
        qCritical() << "Bus labels must match 2D service, slot, ETA and default load/type formatting";
        return false;
    }
    QTest::qWait(100);
    const auto withLabels = capture();
    int labelPixels = 0;
    for (int y = 0; y < withLabels.height(); ++y)
        for (int x = 0; x < withLabels.width(); ++x)
            labelPixels += withLabels.pixel(x, y) != withBus.pixel(x, y);
    auto* label = terrainLabel(preview, QStringLiteral("terrainBusLabel_10_nextBus"));
    if (labelPixels < 30)
    {
        qCritical() << "Bus labels must visibly render" << labelPixels;
        return false;
    }
    if (!testTerrainLabelProjection(preview, label, capture))
        return false;
    map.setDisplayLayer(busMask, false);
    if (!QTest::qWaitFor(
            [&] {
                return !preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus")) && label->isVisible();
            },
            3000))
        return false;
    map.setDisplayLayer(busMask, true);
    vehicle[QStringLiteral("heading")] = std::acos(-1.0) / 2;
    vehicle[QStringLiteral("estimatedArrival")] = QStringLiteral("not-a-date");
    vehicle[QStringLiteral("load")] = QStringLiteral("SDA");
    vehicle[QStringLiteral("type")] = QStringLiteral("DD");
    vehicle[QStringLiteral("longitude")] = vehicle.value(QStringLiteral("longitude")).toDouble() + 0.001;
    service[QStringLiteral("nextBus")] = vehicle;
    service[QStringLiteral("nextBus2")] = missingBus;
    service[QStringLiteral("nextBus3")] = missingBus;
    buses.setArrivals({service});
    if (!QTest::qWaitFor(
            [&] {
                auto* updated = preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus"));
                auto* updatedLabel = terrainLabel(preview, QStringLiteral("terrainBusLabel_10_nextBus"));
                return updated && updated->property("visible").toBool()
                       && updated->property("position").value<QVector3D>().x() > position.x() + 90
                       && std::abs(updated->property("eulerRotation").value<QVector3D>().y() + 90) < 0.01
                       && !preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus2"))
                       && !preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus3")) && updatedLabel
                       && updatedLabel->property("text").toString() == QStringLiteral("Svc 10 (Next)\nArr [SDA,DD]")
                       && updatedLabel->property("worldPosition").value<QVector3D>().x() > position.x() + 90
                       && !terrainLabel(preview, QStringLiteral("terrainBusLabel_10_nextBus2"))
                       && !terrainLabel(preview, QStringLiteral("terrainBusLabel_10_nextBus3"));
            },
            3000))
    {
        qCritical() << "Live buses must move, convert radian headings, and remove unavailable slots";
        return false;
    }
    QTest::qWait(150);
    const QImage updatedBus = capture();
    int updatedPixels = 0;
    for (int y = 0; y < updatedBus.height(); ++y)
        for (int x = 0; x < updatedBus.width(); ++x)
            updatedPixels += updatedBus.pixel(x, y) != withoutBus.pixel(x, y);
    if (updatedPixels < 10)
    {
        qCritical() << "Updated bus models must remain visible" << updatedPixels;
        return false;
    }
    vehicle[QStringLiteral("latitude")] = 0;
    service[QStringLiteral("nextBus")] = vehicle;
    buses.setArrivals({service});
    if (!QTest::qWaitFor(
            [&] {
                auto* updated = preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus"));
                auto* updatedLabel = terrainLabel(preview, QStringLiteral("terrainBusLabel_10_nextBus"));
                return updated && !updated->property("visible").toBool() && updatedLabel
                       && !updatedLabel->property("visible").toBool();
            },
            3000))
        return false;
    buses.setArrivals({});
    map.setDisplayLayer(busMask, false);
    if (!QTest::qWaitFor([&] { return !preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus")); }, 3000)
        || terrainLabel(preview, QStringLiteral("terrainBusLabel_10_nextBus")) || terrain->mesh() != originalMesh)
    {
        qCritical() << "Clearing Bus Tracks must remove markers without rebuilding terrain";
        return false;
    }
    buses.setArrivals(originalArrivals);
    map.setDisplayMask(originalMask);
    QMetaObject::invokeMethod(preview, "resetCamera");
    animation->setProperty("running", true);
    return true;
}

static bool testTerrainRailwayStations(QQuickItem* preview, MapViewModel& map, const std::function<QImage()>& capture)
{
    constexpr std::uint64_t points = 1ULL << 24;
    constexpr std::uint64_t labels = 1ULL << 25;
    const auto originalMask = map.displayMask();
    const auto stations = mrtStations();
    if (stations.size() != 173 || stations[0].toMap().value(QStringLiteral("name")) != QStringLiteral("EW1 Pasir Ris")
        || stations[0].toMap().value(QStringLiteral("colorIndex")).toInt() != 5
        || stations[29].toMap().value(QStringLiteral("colorIndex")).toInt() != 3)
    {
        qCritical() << "Terrain stations must use the 2D station names and line colors";
        return false;
    }
    int stationIndex = -1;
    for (int i = 0; i < stations.size(); ++i)
        if (stations[i].toMap().value(QStringLiteral("name")) == QStringLiteral("NS17 Bishan"))
            stationIndex = i;
    auto* terrain = preview->findChild<TerrainGeometry*>(QStringLiteral("terrainGeometry"));
    if (!terrain || stationIndex < 0)
        return false;
    const auto station = stations[stationIndex].toMap();
    const auto location = terrain->groundPosition(station.value(QStringLiteral("latitude")).toDouble(),
                                                  station.value(QStringLiteral("longitude")).toDouble());
    if (!location.value(QStringLiteral("visible")).toBool())
        return false;
    const auto position = location.value(QStringLiteral("position")).value<QVector3D>();
    const auto center = terrain->terrainCenter();
    QMetaObject::invokeMethod(preview, "resetCamera");
    preview->setProperty("zoomScale", 0.001);
    preview->setProperty(
        "panOffset", QVariant::fromValue(
                         QVector3D(position.x() - center.x(), position.y() - center.y(), position.z() - center.z())));
    map.setDisplayMask((originalMask | points) & ~labels);
    const QString suffix = QString::number(stationIndex);
    const QString itemName = QStringLiteral("terrainRailwayStation_") + suffix;
    const QString pointName = QStringLiteral("terrainRailwayStationMarker_") + suffix;
    const QString labelName = QStringLiteral("terrainRailwayStationLabel_") + suffix;
    if (!QTest::qWaitFor(
            [&] {
                const auto* marker = terrainLabel(preview, pointName);
                return marker && marker->isVisible();
            },
            3000))
    {
        qCritical() << "An enabled station must appear at its terrain location";
        return false;
    }
    auto* item = terrainLabel(preview, itemName);
    auto* marker = terrainLabel(preview, pointName);
    auto* label = terrainLabel(preview, labelName);
    if (!item || !marker || !label || marker->width() != 6 || marker->height() != 6
        || marker->property("color").value<QColor>() != QColor::fromRgbF(0.9, 0.1, 0.2, 0.7) || label->isVisible()
        || label->property("text").toString() != QStringLiteral("NS17 Bishan")
        || item->property("location").toMap().value(QStringLiteral("position")).value<QVector3D>() != position)
    {
        qCritical() << "Station marker, name or geographic position does not match the 2D data";
        return false;
    }
    QTest::qWait(100);
    const QImage withPoints = capture();
    map.setDisplayMask(originalMask & ~(points | labels));
    QTest::qWait(100);
    const QImage withoutPoints = capture();
    int changedPixels = 0;
    for (int y = 0; y < withPoints.height(); ++y)
        for (int x = 0; x < withPoints.width(); ++x)
            changedPixels += withPoints.pixel(x, y) != withoutPoints.pixel(x, y);
    if (changedPixels < 20 || terrainLabel(preview, itemName))
    {
        qCritical() << "Station markers must render and disappear with the railway filter" << changedPixels;
        return false;
    }
    map.setDisplayMask((originalMask | labels) & ~points);
    if (!QTest::qWaitFor(
            [&] {
                const auto* name = terrainLabel(preview, labelName);
                return name && name->isVisible();
            },
            3000))
    {
        qCritical() << "Station labels must appear independently when zoomed in";
        return false;
    }
    marker = terrainLabel(preview, pointName);
    if (!marker || marker->isVisible())
        return false;
    preview->setProperty("perspective", true);
    QTest::qWait(100);
    label = terrainLabel(preview, labelName);
    if (!label || !label->isVisible())
    {
        qCritical() << "Station labels must remain projected in perspective view";
        return false;
    }
    preview->setProperty("perspective", false);
    preview->setProperty("zoomScale", 1.0);
    QTest::qWait(50);
    label = terrainLabel(preview, labelName);
    if (!label || label->property("visible").toBool())
    {
        qCritical() << "Station labels must be hidden when zoomed out";
        return false;
    }
    map.setDisplayMask(originalMask);
    QMetaObject::invokeMethod(preview, "resetCamera");
    return true;
}

static bool testTerrainRailwaysAndFlights(QQuickItem* preview, MapViewModel& map, TestFlightService& flights,
                                          const std::function<QImage()>& capture)
{
    constexpr std::uint64_t railwayMask = 1 << 20;
    constexpr std::uint64_t flightsMask = 1 << 26;
    constexpr std::uint64_t labelMask = 1 << 27;
    constexpr std::uint64_t trailsMask = 1 << 28;
    const auto originalMask = map.displayMask();
    auto* railway = preview->findChild<TerrainRoadGeometry*>(QStringLiteral("terrainRoadGeometry_railway"));
    auto* terrain = preview->findChild<TerrainGeometry*>(QStringLiteral("terrainGeometry"));
    auto* trails = preview->findChild<TerrainFlightTrailGeometry*>(QStringLiteral("terrainFlightTrails"));
    auto* animation = preview->findChild<QObject*>(QStringLiteral("waterAnimation"));
    if (!railway || !terrain || !animation || !trails)
        return false;
    animation->setProperty("running", false);
    if (!testTerrainRailwayStations(preview, map, capture))
        return false;
    map.setDisplayLayer(labelMask, false);
    map.setDisplayLayer(railwayMask, true);
    if (!QTest::qWaitFor([&] { return !railway->busy() && railway->generationCount() > 0; }, 60000)
        || railway->vertexData().isEmpty())
    {
        qCritical() << "Railways must generate a draped mesh" << railway->errorString();
        return false;
    }
    const QByteArray vertices = railway->vertexData();
    const auto center = terrain->terrainCenter();
    QVector3D closest;
    double best = std::numeric_limits<double>::max();
    for (qsizetype i = 0; i + 6 * qsizetype(sizeof(float)) <= vertices.size(); i += 6 * sizeof(float))
    {
        float packed[6];
        std::memcpy(packed, vertices.constData() + i, sizeof(packed));
        const double distance = std::hypot(double(packed[0]) - center.x(), double(packed[2]) - center.z());
        if (distance < best)
        {
            best = distance;
            closest = QVector3D(packed[0] - center.x(), 0, packed[2] - center.z());
        }
    }
    preview->setProperty("zoomScale", 0.1);
    preview->setProperty("panOffset", QVariant::fromValue(closest));
    map.setDisplayLayer(railwayMask, false);
    QTest::qWait(150);
    const QImage withoutRail = capture();
    map.setDisplayLayer(railwayMask, true);
    QTest::qWait(150);
    const QImage withRail = capture();
    int railPixels = 0;
    for (int y = 0; y < withRail.height(); ++y)
        for (int x = 0; x < withRail.width(); ++x)
            railPixels += withRail.pixel(x, y) != withoutRail.pixel(x, y);
    if (railPixels < 5 || railway->generationCount() != 1 || railway->vertexData() != vertices)
    {
        qCritical() << "Railways must render and reuse their mesh when toggled" << railPixels;
        return false;
    }
    QMetaObject::invokeMethod(preview, "resetCamera");
    const auto hit = terrain->pickRay(QVector3D(center.x(), 100000, center.z()), QVector3D(0, -1, 0), 200000);
    if (!hit.value(QStringLiteral("hit")).toBool())
        return false;
    const auto lowFlight = terrain->flightPosition(hit.value(QStringLiteral("latitude")).toDouble(),
                                                   hit.value(QStringLiteral("longitude")).toDouble(), 0);
    const auto lowPosition = lowFlight.value(QStringLiteral("position")).value<QVector3D>();
    const auto ground =
        terrain->pickRay(QVector3D(lowPosition.x(), 100000, lowPosition.z()), QVector3D(0, -1, 0), 200000);
    if (!lowFlight.value(QStringLiteral("visible")).toBool() || !ground.value(QStringLiteral("hit")).toBool()
        || lowPosition.y() < ground.value(QStringLiteral("worldPosition")).value<QVector3D>().y() + 99.9f)
    {
        qCritical() << "Low aircraft must remain above the rendered terrain" << ground << lowFlight;
        return false;
    }
    preview->setProperty("zoomScale", 0.0125);
    QVariantMap aircraft{{QStringLiteral("hex"), QStringLiteral("test")},
                         {QStringLiteral("callsign"), QStringLiteral("SQ123")},
                         {QStringLiteral("latitude"), hit.value(QStringLiteral("latitude"))},
                         {QStringLiteral("longitude"), hit.value(QStringLiteral("longitude"))},
                         {QStringLiteral("altitude"), 9000},
                         {QStringLiteral("heading"), 0}};
    QVariantList history;
    for (int i = 0; i < 4; ++i)
        history.append(QVariantMap{
            {QStringLiteral("latitude"), aircraft.value(QStringLiteral("latitude"))},
            {QStringLiteral("longitude"), aircraft.value(QStringLiteral("longitude")).toDouble() - (3 - i) * 0.04},
            {QStringLiteral("altitude"), 6000 + i * 1000}});
    aircraft.insert(QStringLiteral("history"), history);
    const auto aircraftPosition = terrain
                                      ->flightPosition(aircraft.value(QStringLiteral("latitude")).toDouble(),
                                                       aircraft.value(QStringLiteral("longitude")).toDouble(),
                                                       aircraft.value(QStringLiteral("altitude")).toDouble())
                                      .value(QStringLiteral("position"))
                                      .value<QVector3D>();
    preview->setProperty("panOffset", QVariant::fromValue(aircraftPosition - terrain->terrainCenter()));
    flights.setAircraft({aircraft});
    map.setDisplayLayer(flightsMask, false);
    map.setDisplayLayer(trailsMask, false);
    QTest::qWait(150);
    const QImage withoutFlight = capture();
    map.setDisplayLayer(flightsMask, true);
    if (!QTest::qWaitFor([&] { return preview->findChild<QObject*>(QStringLiteral("terrainFlight_test")); }, 3000))
    {
        qCritical() << "Enabled flights must create a live marker";
        return false;
    }
    QTest::qWait(150);
    const QImage withFlight = capture();
    int flightPixels = 0;
    for (int y = 0; y < withFlight.height(); ++y)
        for (int x = 0; x < withFlight.width(); ++x)
            flightPixels += withFlight.pixel(x, y) != withoutFlight.pixel(x, y);
    auto* flight = preview->findChild<QObject*>(QStringLiteral("terrainFlight_test"));
    const double frameRadius = preview->property("frameRadius").toDouble();
    const double branchZoom = std::pow(150.0 / (frameRadius * 0.22), 2);
    for (double zoom : {branchZoom * 0.25, branchZoom * 4.0, 0.0125})
    {
        preview->setProperty("zoomScale", zoom);
        const double originalMarkerSize = std::max(150.0, frameRadius * std::sqrt(zoom) * 0.22);
        const auto modelScale = flight->property("scale").value<QVector3D>();
        const double expectedScale = originalMarkerSize / 1200.0;
        if (std::abs(modelScale.x() - expectedScale) > expectedScale * 1e-5
            || std::abs(modelScale.y() - expectedScale) > expectedScale * 1e-5
            || std::abs(modelScale.z() - expectedScale) > expectedScale * 1e-5)
        {
            qCritical() << "Aircraft dimensions must be one twelfth of their original size" << zoom << modelScale
                        << expectedScale;
            return false;
        }
    }
    QTest::qWait(150);
    auto* model = flight->findChild<QObject*>(QStringLiteral("aircraftAirliner"));
    auto* mesh = preview->findChild<AircraftGeometry*>(QStringLiteral("sharedAircraftGeometry"));
    if (!model || !mesh || mesh->vertexData().isEmpty())
    {
        qCritical() << "Flight marker must use the shared airliner geometry";
        return false;
    }
    float innerLeading[2] = {100, 100}, outerLeading[2] = {100, 100};
    struct WingRootBounds
    {
        float leading = 100;
        float trailing = -100;
        float bottom = 100;
        float top = -100;
    };
    WingRootBounds wingRoots[2][2];
    const auto planeData = mesh->vertexData();
    for (qsizetype i = 0; i + 10 * qsizetype(sizeof(float)) <= planeData.size(); i += 10 * sizeof(float))
    {
        float vertex[10];
        std::memcpy(vertex, planeData.constData() + i, sizeof(vertex));
        const int side = vertex[0] < 0 ? 0 : 1;
        const float span = std::abs(vertex[0]);
        for (int station : {0, 1})
        {
            if (std::abs(span - (station == 0 ? 3.8f : 14.0f)) < 0.001f && vertex[2] > -26 && vertex[2] < 26)
            {
                auto& bounds = wingRoots[side][station];
                bounds.leading = std::min(bounds.leading, vertex[2]);
                bounds.trailing = std::max(bounds.trailing, vertex[2]);
                bounds.bottom = std::min(bounds.bottom, vertex[1]);
                bounds.top = std::max(bounds.top, vertex[1]);
            }
        }
        if (span >= 12 && span <= 16 && vertex[1] >= -2 && vertex[2] < 26)
            innerLeading[side] = std::min(innerLeading[side], vertex[2]);
        if (span >= 45 && vertex[1] >= -2)
            outerLeading[side] = std::min(outerLeading[side], vertex[2]);
    }
    for (int side : {0, 1})
    {
        for (int station : {0, 1})
        {
            const auto& bounds = wingRoots[side][station];
            const float chord = bounds.trailing - bounds.leading;
            const float thickness = bounds.top - bounds.bottom;
            if (chord <= 0 || chord > (station == 0 ? 20.0f : 18.0f) + 0.001f || thickness <= 0
                || thickness > (station == 0 ? 1.1f : 0.9f) + 0.001f)
            {
                qCritical() << "Both wing roots must have a narrower chord and thinner profile" << side << station
                            << chord << thickness;
                return false;
            }
        }
        if (innerLeading[side] >= outerLeading[side] || outerLeading[side] == 100)
        {
            qCritical() << "Both wings must sweep aft toward their tips" << side << innerLeading[side]
                        << outerLeading[side];
            return false;
        }
    }
    const QVector3D previous = flight->property("position").value<QVector3D>();
    aircraft[QStringLiteral("heading")] = 90;
    flights.setAircraft({aircraft});
    if (!QTest::qWaitFor(
            [&] {
                auto* updated = preview->findChild<QObject*>(QStringLiteral("terrainFlight_test"));
                return updated && std::abs(updated->property("eulerRotation").value<QVector3D>().y() + 90) < 0.01;
            },
            3000))
    {
        qCritical() << "Aircraft must rotate clockwise to follow heading";
        return false;
    }
    QTest::qWait(150);
    const QImage turnedFlight = capture();
    int rotatedPixels = 0, visibleAfterUpdate = 0;
    for (int y = 0; y < withFlight.height(); ++y)
        for (int x = 0; x < withFlight.width(); ++x)
        {
            rotatedPixels += withFlight.pixel(x, y) != turnedFlight.pixel(x, y);
            visibleAfterUpdate += withoutFlight.pixel(x, y) != turnedFlight.pixel(x, y);
        }
    if (rotatedPixels < 5 || visibleAfterUpdate < 20)
    {
        qCritical() << "Changing aircraft heading must leave a visible rotated model" << rotatedPixels
                    << visibleAfterUpdate;
        return false;
    }
    map.setDisplayLayer(labelMask, true);
    if (!QTest::qWaitFor(
            [&] {
                auto* label = terrainLabel(preview, QStringLiteral("terrainFlightLabel_test"));
                return label && label->isVisible()
                       && label->property("text").toString() == QStringLiteral("SQ123\n9000");
            },
            3000))
    {
        auto* failedLabel = terrainLabel(preview, QStringLiteral("terrainFlightLabel_test"));
        qCritical() << "Flight labels must show the 2D callsign and barometric altitude" << failedLabel
                    << (failedLabel ? failedLabel->property("text") : QVariant())
                    << (failedLabel ? failedLabel->property("screenPosition") : QVariant())
                    << (failedLabel ? failedLabel->property("markerVisible") : QVariant());
        return false;
    }
    QTest::qWait(100);
    const auto labelledFlight = capture();
    int labelPixels = 0;
    for (int y = 0; y < labelledFlight.height(); ++y)
        for (int x = 0; x < labelledFlight.width(); ++x)
            labelPixels += labelledFlight.pixel(x, y) != turnedFlight.pixel(x, y);
    auto* label = terrainLabel(preview, QStringLiteral("terrainFlightLabel_test"));
    if (labelPixels < 30)
    {
        qCritical() << "Flight labels must visibly render" << labelPixels;
        return false;
    }
    if (!testTerrainLabelProjection(preview, label, capture))
        return false;
    map.setDisplayLayer(flightsMask, false);
    if (!QTest::qWaitFor(
            [&] { return label->isVisible() && !preview->findChild<QObject*>(QStringLiteral("terrainFlight_test")); },
            3000))
        return false;
    map.setDisplayLayer(labelMask, false);
    if (!QTest::qWaitFor([&] { return !terrainLabel(preview, QStringLiteral("terrainFlightLabel_test")); }, 3000))
        return false;
    QTest::qWait(150);
    const QImage withoutTrail = capture();
    map.setDisplayLayer(trailsMask, true);
    if (!QTest::qWaitFor([&] { return trails->vertexData().size() == 18 * 7 * qsizetype(sizeof(float)); }, 3000))
    {
        qCritical() << "Flight history must generate batched trail segments" << trails->vertexData().size()
                    << trails->errorString();
        return false;
    }
    QTest::qWait(150);
    const QImage withTrail = capture();
    int trailPixels = 0;
    for (int y = 0; y < withTrail.height(); ++y)
        for (int x = 0; x < withTrail.width(); ++x)
            trailPixels += withTrail.pixel(x, y) != withoutTrail.pixel(x, y);
    float firstAlpha, lastAlpha, firstHeight, lastHeight;
    const auto trailData = trails->vertexData();
    std::memcpy(&firstAlpha, trailData.constData() + 6 * sizeof(float), sizeof(float));
    std::memcpy(&lastAlpha, trailData.constData() + trailData.size() - sizeof(float), sizeof(float));
    std::memcpy(&firstHeight, trailData.constData() + sizeof(float), sizeof(float));
    std::memcpy(&lastHeight, trailData.constData() + trailData.size() - 6 * sizeof(float), sizeof(float));
    if (trailPixels < 5 || std::abs(firstAlpha - 0.1f) > 0.001f || std::abs(lastAlpha - 1.0f) > 0.001f
        || std::abs(firstHeight - 1828.8f) > 1 || std::abs(lastHeight - 2743.2f) > 1)
    {
        qCritical() << "Flight trails must render recorded altitudes and fade towards the oldest sample" << trailPixels
                    << firstAlpha << lastAlpha << firstHeight << lastHeight;
        return false;
    }
    QVariantMap second = aircraft;
    second[QStringLiteral("hex")] = QStringLiteral("second");
    second[QStringLiteral("history")] = QVariantList{history.last()};
    flights.setAircraft({aircraft, second});
    QTest::qWait(150);
    if (trails->vertexData().size() != trailData.size())
    {
        qCritical() << "Trails must not connect different aircraft";
        return false;
    }
    QVariantMap outside = history[1].toMap();
    outside[QStringLiteral("longitude")] = 0.0;
    history[1] = outside;
    aircraft[QStringLiteral("history")] = history;
    flights.setAircraft({aircraft});
    if (!QTest::qWaitFor([&] { return trails->vertexData().size() == 6 * 7 * qsizetype(sizeof(float)); }, 3000))
    {
        qCritical() << "Trails must not connect across samples outside terrain coverage";
        return false;
    }
    flights.setAircraft({});
    if (!QTest::qWaitFor([&] { return trails->vertexData().isEmpty(); }, 3000))
    {
        qCritical() << "Removed flights must clear their trails";
        return false;
    }
    flights.setAircraft({aircraft});
    map.setDisplayLayer(trailsMask, false);
    map.setDisplayLayer(flightsMask, true);
    map.setDisplayLayer(labelMask, true);
    auto* trailsModel = preview->findChild<QObject*>(QStringLiteral("terrainFlightTrailsModel"));
    if (!trailsModel || trailsModel->property("visible").toBool())
    {
        qCritical() << "The flight trail layer must respect its visibility bit";
        return false;
    }
    aircraft[QStringLiteral("longitude")] = aircraft.value(QStringLiteral("longitude")).toDouble() + 0.01;
    aircraft[QStringLiteral("callsign")] = QStringLiteral("SQ456");
    aircraft[QStringLiteral("altitude")] = 9001;
    flights.setAircraft({aircraft});
    if (!QTest::qWaitFor(
            [&] {
                auto* updated = preview->findChild<QObject*>(QStringLiteral("terrainFlight_test"));
                auto* updatedLabel = terrainLabel(preview, QStringLiteral("terrainFlightLabel_test"));
                return updated && updated->property("position").value<QVector3D>().x() > previous.x() + 500
                       && updatedLabel && updatedLabel->property("text").toString() == QStringLiteral("SQ456\n9001")
                       && updatedLabel->property("worldPosition").value<QVector3D>().x() > previous.x() + 500;
            },
            3000)
        || flightPixels < 5 || previous.y() < 914)
    {
        qCritical() << "Live flight markers must render at altitude and follow updates" << flightPixels << previous;
        return false;
    }
    aircraft[QStringLiteral("longitude")] = 0.0;
    flights.setAircraft({aircraft});
    if (!QTest::qWaitFor(
            [&] {
                auto* updated = preview->findChild<QObject*>(QStringLiteral("terrainFlight_test"));
                auto* updatedLabel = terrainLabel(preview, QStringLiteral("terrainFlightLabel_test"));
                return updated && !updated->property("visible").toBool() && updatedLabel
                       && !updatedLabel->property("visible").toBool();
            },
            3000))
    {
        qCritical() << "Aircraft outside terrain coverage must not be shown";
        return false;
    }
    flights.setAircraft({});
    if (!QTest::qWaitFor(
            [&] {
                return !preview->findChild<QObject*>(QStringLiteral("terrainFlight_test"))
                       && !terrainLabel(preview, QStringLiteral("terrainFlightLabel_test"));
            },
            3000))
    {
        qCritical() << "Removed flights must remove their markers";
        return false;
    }
    map.setDisplayMask(originalMask);
    QMetaObject::invokeMethod(preview, "resetCamera");
    animation->setProperty("running", true);
    return true;
}
#endif

#ifdef HMIIOS_ENABLE_3D_TERRAIN
static bool testTerrainCompass(QQuickItem* preview, const std::function<QImage()>& capture)
{
    auto* compass = preview->findChild<QQuickItem*>(QStringLiteral("terrainCompass"));
    auto* heading = preview->findChild<QObject*>(QStringLiteral("terrainCompassHeading"));
    auto* canvas = preview->findChild<QQuickItem*>(QStringLiteral("terrainPreviewView"));
    if (!compass || !heading || !canvas || !compass->isVisible())
    {
        qCritical() << "The terrain viewport must show its spherical compass";
        return false;
    }
    const auto originalYaw = preview->property("cameraYaw");
    const auto originalPitch = preview->property("cameraPitch");
    const auto originalZoom = preview->property("zoomScale");
    const auto originalPan = preview->property("panOffset");
    const auto originalPerspective = preview->property("perspective");
    const auto compassSize = compass->size();
    const auto center = compass->mapToItem(preview, QPointF(60, 60));
    const auto redPixels = [&](const QImage& image) {
        int count = 0;
        for (int y = -43; y <= 43; ++y)
            for (int x = -43; x <= 43; ++x)
                if (x * x + y * y < 43 * 43)
                {
                    const auto pixel = image.pixelColor(qRound(center.x()) + x, qRound(center.y()) + y);
                    count += pixel.red() > 180 && pixel.green() < 120 && pixel.blue() < 120;
                }
        return count;
    };
    QImage first;
    for (const auto& orientation : {std::pair{0.0, 90.0}, std::pair{90.0, 40.0}, std::pair{180.0, 270.0},
                                    std::pair{270.0, 40.0}, std::pair{395.0, 40.0}, std::pair{-30.0, 290.0}})
    {
        preview->setProperty("cameraYaw", orientation.first);
        preview->setProperty("cameraPitch", orientation.second);
        QTest::qWait(80);
        const auto image = capture();
        auto* camera = preview->findChild<QObject*>(preview->property("perspective").toBool()
                                                        ? QStringLiteral("terrainPerspectiveCamera")
                                                        : QStringLiteral("terrainOrthographicCamera"));
        const auto expected = camera->property("sceneTransform")
                                  .value<QMatrix4x4>()
                                  .inverted()
                                  .mapVector(QVector3D(0, 0, -1))
                                  .normalized();
        const auto actual = compass->property("northDirection").value<QVector3D>();
        const int bearing = qRound(std::fmod(std::fmod(orientation.first, 360.0) + 360.0, 360.0)) % 360;
        if ((expected - actual).length() > 0.001f
            || heading->property("text").toString() != QStringLiteral("%1\u00b0").arg(bearing) || redPixels(image) < 20)
        {
            qCritical() << "The rendered compass must follow actual camera yaw/pitch and wrap its heading"
                        << orientation.first << orientation.second << expected << actual << heading->property("text");
            return false;
        }
        if (first.isNull())
            first = image;
        else if (orientation.first == 90)
        {
            int changed = 0;
            for (int y = -43; y <= 43; ++y)
                for (int x = -43; x <= 43; ++x)
                    if (x * x + y * y < 43 * 43)
                        changed += first.pixel(qRound(center.x()) + x, qRound(center.y()) + y)
                                   != image.pixel(qRound(center.x()) + x, qRound(center.y()) + y);
            if (changed < 30)
            {
                qCritical() << "Changing camera orientation must repaint the spherical compass";
                return false;
            }
        }
    }
    const auto before = capture();
    preview->setProperty("zoomScale", originalZoom.toDouble() * 0.8);
    preview->setProperty("panOffset", QVariant::fromValue(originalPan.value<QVector3D>() + QVector3D(50, 0, 30)));
    preview->setProperty("perspective", !originalPerspective.toBool());
    QTest::qWait(80);
    const auto after = capture();
    const auto corner = compass->mapToItem(canvas, QPointF());
    if (compass->size() != compassSize || std::abs(corner.x() + compass->width() - canvas->width()) > 0.5
        || std::abs(corner.y()) > 0.5)
    {
        qCritical() << "The compass must remain screen-sized in the canvas's top-right corner";
        return false;
    }
    for (int y = -43; y <= 43; ++y)
        for (int x = -43; x <= 43; ++x)
            if (x * x + y * y < 43 * 43
                && before.pixel(qRound(center.x()) + x, qRound(center.y()) + y)
                       != after.pixel(qRound(center.x()) + x, qRound(center.y()) + y))
            {
                qCritical() << "Zoom, pan and perspective must not change compass orientation";
                return false;
            }
    preview->setProperty("cameraYaw", originalYaw);
    preview->setProperty("cameraPitch", originalPitch);
    preview->setProperty("zoomScale", originalZoom);
    preview->setProperty("panOffset", originalPan);
    preview->setProperty("perspective", false);
    QTest::qWait(80);
    capture();
    const auto panBefore = preview->property("panOffset").value<QVector3D>();
    const auto start = compass->mapToScene(QPointF(60, 60));
    const auto mouse = [&](QEvent::Type type, const QPointF& point, Qt::MouseButton button, Qt::MouseButtons buttons) {
        QMouseEvent event(type, point, preview->window()->mapToGlobal(point.toPoint()), button, buttons,
                          Qt::NoModifier);
        QCoreApplication::sendEvent(preview->window(), &event);
    };
    mouse(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, start + QPointF(20, 10), Qt::NoButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, start + QPointF(20, 10), Qt::LeftButton, Qt::NoButton);
    preview->setProperty("slideSpeed", 0);
    if ((preview->property("panOffset").value<QVector3D>() - panBefore).length() < 0.1f
        || preview->property("cameraYaw") != originalYaw || preview->property("cameraPitch") != originalPitch)
    {
        qCritical() << "The spherical compass must not block terrain navigation";
        return false;
    }
    preview->setProperty("cameraYaw", originalYaw);
    preview->setProperty("cameraPitch", originalPitch);
    preview->setProperty("zoomScale", originalZoom);
    preview->setProperty("panOffset", originalPan);
    preview->setProperty("perspective", originalPerspective);
    QTest::qWait(80);
    return true;
}

static bool testTerrainHud(QQuickWindow& window, QQuickItem* root, QQuickItem* preview, TerrainGeometry& geometry)
{
    auto* hud = preview->findChild<QQuickItem*>(QStringLiteral("terrainHud"));
    auto* canvas = preview->findChild<QQuickItem*>(QStringLiteral("terrainPreviewView"));
    auto* coordinates = preview->findChild<QObject*>(QStringLiteral("terrainHudCoordinates"));
    auto* refresh = preview->findChild<QObject*>(QStringLiteral("terrainHudRefreshRate"));
    auto* status = root->findChild<QObject*>(QStringLiteral("renderFpsStatus"));
    auto* fpsLabel = root->findChild<QObject*>(QStringLiteral("renderFpsLabel"));
    if (!hud || !canvas || !coordinates || !refresh || !status || !fpsLabel || !hud->isVisible())
    {
        qCritical() << "Terrain HUD must be visible and expose its values" << hud << canvas << coordinates << refresh
                    << (hud && hud->isVisible()) << preview->size();
        return false;
    }
    const auto mouse = [&](QEvent::Type type, const QPointF& point, Qt::MouseButton button, Qt::MouseButtons buttons) {
        QMouseEvent event(type, point, window.mapToGlobal(point.toPoint()), button, buttons, Qt::NoModifier);
        QCoreApplication::sendEvent(&window, &event);
    };
    const auto callCoordinates = [&](double x, double y) {
        QVariant value;
        if (!QMetaObject::invokeMethod(preview, "hudCoordinates", Q_RETURN_ARG(QVariant, value),
                                       Q_ARG(QVariant, QVariant(x)), Q_ARG(QVariant, QVariant(y))))
            return QVariantMap{};
        return value.metaType() == QMetaType::fromType<QJSValue>() ? value.value<QJSValue>().toVariant().toMap()
                                                                   : value.toMap();
    };
    for (const bool perspective : {false, true})
    {
        QMetaObject::invokeMethod(preview, "resetCamera");
        preview->setProperty("perspective", perspective);
        QTest::qWait(50);
        window.grabWindow();
        const auto expected = geometry.mapCoordinates(5000, -5000);
        const auto surface = geometry.pickRay({5000, 10000, -5000}, {0, -1, 0}, 20000);
        QVariant projected;
        QMetaObject::invokeMethod(preview, "projectPoint", Q_RETURN_ARG(QVariant, projected),
                                  Q_ARG(QVariant, QVariant::fromValue(QVector3D(5000, 0, -5000))));
        const auto point = projected.value<QVector3D>();
        const auto actual = callCoordinates(point.x(), point.y());
        if (!expected.value(QStringLiteral("visible")).toBool() || !actual.value(QStringLiteral("visible")).toBool()
            || !surface.value(QStringLiteral("hit")).toBool()
            || std::abs(expected.value(QStringLiteral("longitude")).toDouble()
                        - surface.value(QStringLiteral("longitude")).toDouble())
                   > 0.000001
            || std::abs(expected.value(QStringLiteral("latitude")).toDouble()
                        - surface.value(QStringLiteral("latitude")).toDouble())
                   > 0.000001
            || std::abs(actual.value(QStringLiteral("longitude")).toDouble()
                        - expected.value(QStringLiteral("longitude")).toDouble())
                   > 0.00001
            || std::abs(actual.value(QStringLiteral("latitude")).toDouble()
                        - expected.value(QStringLiteral("latitude")).toDouble())
                   > 0.00001
            || callCoordinates(-1, -1).value(QStringLiteral("visible")).toBool()
            || geometry.mapCoordinates(1e9, 1e9).value(QStringLiteral("visible")).toBool())
        {
            qCritical() << "HUD coordinates must follow the visible sea-level projection" << perspective << actual;
            return false;
        }
        const auto scenePoint = canvas->mapToScene(QPointF(point.x(), point.y()));
        mouse(QEvent::MouseMove, scenePoint, Qt::NoButton, Qt::NoButton);
        const auto hoverValue = hud->property("coordinates");
        const auto hover = hoverValue.metaType() == QMetaType::fromType<QJSValue>()
                               ? hoverValue.value<QJSValue>().toVariant().toMap()
                               : hoverValue.toMap();
        if (!hover.value(QStringLiteral("visible")).toBool()
            || std::abs(hover.value(QStringLiteral("longitude")).toDouble()
                        - expected.value(QStringLiteral("longitude")).toDouble())
                   > 0.00001
            || !coordinates->property("text").toString().startsWith(QStringLiteral("Coord: [")))
        {
            qCritical() << "HUD coordinates must update on mouse hover" << coordinates->property("text");
            return false;
        }
        const double initialScale = hud->property("scalePixels").toDouble();
        preview->setProperty("zoomScale", 0.5);
        QTest::qWait(50);
        window.grabWindow();
        const double zoomedScale = hud->property("scalePixels").toDouble();
        if (initialScale <= 0 || std::abs(zoomedScale / initialScale - 2) > 0.02)
        {
            qCritical() << "HUD local scale must follow camera zoom" << perspective << initialScale << zoomedScale;
            return false;
        }
    }
    if (!QTest::qWaitFor([&] { return hud->property("refreshRate").toInt() > 0; }, 2500))
    {
        qCritical() << "HUD must count presented frames" << refresh->property("text");
        return false;
    }
    for (const int rate : {-1, 37, 53})
    {
        hud->setProperty("refreshRate", rate);
        const QString value = rate < 0 ? QStringLiteral("--") : QString::number(rate);
        if (status->property("renderFps").toInt() != rate || !fpsLabel->property("text").toString().endsWith(value))
        {
            qCritical() << "Status-bar FPS must follow the terrain presentation rate" << rate
                        << status->property("renderFps") << fpsLabel->property("text");
            return false;
        }
    }
    hud->setProperty("refreshRate", -1);
    if (!QTest::qWaitFor(
            [&] {
                const int rate = hud->property("refreshRate").toInt();
                return rate > 0 && status->property("renderFps").toInt() == rate;
            },
            2500))
    {
        qCritical() << "Terrain presentation must update the status-bar FPS";
        return false;
    }
    preview->setProperty("perspective", false);
    preview->setProperty("cameraPitch", 0);
    QTest::qWait(50);
    window.grabWindow();
    if (callCoordinates(canvas->width() / 2, canvas->height() / 2).value(QStringLiteral("visible")).toBool())
    {
        qCritical() << "A ray parallel to the sea-level plane must not produce HUD coordinates";
        return false;
    }
    QMetaObject::invokeMethod(preview, "resetCamera");
    preview->setProperty("perspective", false);
    QTest::qWait(50);
    const auto start = hud->mapToScene(QPointF(30, 30));
    const auto before = preview->property("panOffset").value<QVector3D>();
    mouse(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, start + QPointF(20, 10), Qt::NoButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, start + QPointF(20, 10), Qt::LeftButton, Qt::NoButton);
    if ((preview->property("panOffset").value<QVector3D>() - before).length() < 0.1)
    {
        qCritical() << "HUD must not block terrain navigation";
        return false;
    }
    QMetaObject::invokeMethod(preview, "resetCamera");
    return true;
}

static bool testTerrainNavigation(QQuickWindow& window, QQuickItem* root, QQuickItem* preview,
                                  TerrainGeometry& geometry, TestController& controller)
{
    const auto call = [&](const char* method, double x, double y) {
        return QMetaObject::invokeMethod(preview, method, Q_ARG(QVariant, QVariant(x)), Q_ARG(QVariant, QVariant(y)));
    };
    const auto project = [&](const QVector3D& point) {
        QVariant value;
        QMetaObject::invokeMethod(preview, "projectPoint", Q_RETURN_ARG(QVariant, value),
                                  Q_ARG(QVariant, QVariant::fromValue(point)));
        return value.value<QVector3D>();
    };
    const auto mapProperty = controller.terrainContours().value<TerrainContours>().coast->property;
    for (const bool perspective : {false, true})
    {
        QMetaObject::invokeMethod(preview, "resetCamera");
        preview->setProperty("perspective", perspective);
        QTest::qWait(50);
        window.grabWindow();
        if (!terrainFitsCamera(preview, geometry))
        {
            qCritical() << "Camera does not frame the scene" << perspective << preview->size();
            return false;
        }
        const auto expected = geometry.pickRay({5000, 10000, -5000}, {0, -1, 0}, 20000);
        const auto world = expected.value(QStringLiteral("worldPosition")).value<QVector3D>();
        const auto screen = project(world);
        QVariant picked;
        if (!expected.value(QStringLiteral("hit")).toBool() || screen.z() < 0
            || !QMetaObject::invokeMethod(preview, "pickAt", Q_RETURN_ARG(QVariant, picked),
                                          Q_ARG(QVariant, QVariant(screen.x())), Q_ARG(QVariant, QVariant(screen.y()))))
            return false;
        const auto result = picked.metaType() == QMetaType::fromType<QJSValue>()
                                ? picked.value<QJSValue>().toVariant().toMap()
                                : picked.toMap();
        const auto position = result.value(QStringLiteral("worldPosition")).value<QVector3D>();
        const auto map = result.value(QStringLiteral("mapPosition")).toPointF();
        if (!result.value(QStringLiteral("hit")).toBool() || (position - world).length() > 0.2
            || std::abs(
                   X_WGS84_BUILD_COORD_TO_MAP_COORD(result.value(QStringLiteral("longitude")).toDouble(), mapProperty)
                   - map.x())
                   > 0.01
            || std::abs(
                   Y_WGS84_BUILD_COORD_TO_MAP_COORD(result.value(QStringLiteral("latitude")).toDouble(), mapProperty)
                   - map.y())
                   > 0.01
            || controller.statusMessage().isEmpty())
        {
            qCritical() << "Screen rays must recover visible triangles and round-trip geographic coordinates" << result;
            return false;
        }
        const auto centre = geometry.terrainCenter();
        const auto before = project(centre);
        if (!call("panBy", 30, -15))
            return false;
        QTest::qWait(30);
        window.grabWindow();
        const auto after = project(centre);
        if (std::abs(after.x() - before.x() - 30) > 0.5 || std::abs(after.y() - before.y() + 15) > 0.5)
        {
            qCritical() << "Pan must follow logical screen pixels" << before << after;
            return false;
        }
        preview->setProperty("panOffset", QVariant::fromValue(QVector3D(-geometry.terrainRadius() * 1.99, 0, 0)));
        QTest::qWait(30);
        window.grabWindow();
        call("panBy", 30, 0);
        if (std::abs(preview->property("panOffset").value<QVector3D>().length() - geometry.terrainRadius() * 2) > 0.1)
        {
            qCritical() << "Pan limit mismatch" << perspective << preview->property("panOffset")
                        << geometry.terrainRadius();
            return false;
        }
        QTest::qWait(30);
        window.grabWindow();
        call("panBy", -30, 0);
        if (preview->property("panOffset").value<QVector3D>().length() >= geometry.terrainRadius() * 2 - 1)
        {
            qCritical() << "Panning back from the limit must not get stuck behind the near clip plane";
            return false;
        }
        QMetaObject::invokeMethod(preview, "resetCamera");
        call("orbitBy", 2000, 2000);
        if (preview->property("cameraPitch").toDouble() != 180 || preview->property("cameraYaw").toDouble() != 15)
        {
            qCritical() << "Orbit must wrap through full rotations" << preview->property("cameraPitch")
                        << preview->property("cameraYaw");
            return false;
        }
        call("orbitBy", -2000, -2000);
        if (preview->property("cameraPitch").toDouble() != 40 || preview->property("cameraYaw").toDouble() != 35)
        {
            qCritical() << "Reverse orbit must recover the initial orientation";
            return false;
        }
        call("orbitBy", 0, -440);
        QTest::qWait(30);
        window.grabWindow();
        const auto belowBefore = project(centre);
        call("panBy", 30, -15);
        QTest::qWait(30);
        window.grabWindow();
        const auto belowAfter = project(centre);
        if (preview->property("cameraPitch").toDouble() != 290 || std::abs(belowAfter.x() - belowBefore.x() - 30) > 0.5
            || std::abs(belowAfter.y() - belowBefore.y() + 15) > 0.5)
        {
            qCritical() << "Orbit and ground-plane panning must work beneath the terrain" << belowBefore << belowAfter;
            return false;
        }
        QMetaObject::invokeMethod(preview, "resetCamera");
        for (double steps : {30.0, -70.0, 40.0})
        {
            const double expectedZoom = preview->property("zoomScale").toDouble() * std::pow(0.85, steps);
            QMetaObject::invokeMethod(preview, "zoomBy", Q_ARG(QVariant, QVariant(steps)));
            const double actualZoom = preview->property("zoomScale").toDouble();
            const double expectedDistance = preview->property("fitDistance").toDouble() * expectedZoom;
            if (std::abs(actualZoom - expectedZoom) > expectedZoom * 1e-6
                || std::abs(preview->property("cameraDistance").toDouble() - expectedDistance)
                       > expectedDistance * 1e-6)
            {
                qCritical() << "Zoom and orbit distance must continue beyond the former limits" << steps << actualZoom
                            << expectedZoom;
                return false;
            }
        }
        const double validZoom = preview->property("zoomScale").toDouble();
        for (double steps : {10000.0, -10000.0})
        {
            QMetaObject::invokeMethod(preview, "zoomBy", Q_ARG(QVariant, QVariant(steps)));
            if (preview->property("zoomScale").toDouble() != validZoom || controller.statusMessage().isEmpty())
            {
                qCritical() << "Unrepresentable zoom must report an error and preserve the camera";
                return false;
            }
        }
    }
    const auto lake = geometry.pickRay({0, 10000, 0}, {0, -1, 0}, 20000);
    const auto sea = geometry.pickRay({-7000, 10000, 3000}, {0, -1, 0}, 20000);
    if (lake.value(QStringLiteral("surface")).toString() != QStringLiteral("inlandWater")
        || sea.value(QStringLiteral("surface")).toString() != QStringLiteral("sea")
        || sea.value(QStringLiteral("elevationMetres")).toDouble() != 0
        || !geometry.pickRay({}, {}, 100).contains(QStringLiteral("error")))
        return false;
    QMetaObject::invokeMethod(preview, "resetCamera");
    preview->setProperty("perspective", false);
    QTest::qWait(30);
    window.grabWindow();
    const auto* canvas = preview->findChild<QQuickItem*>(QStringLiteral("terrainPreviewView"));
    const QPointF start = canvas->mapToScene(QPointF(canvas->width() / 2, canvas->height() / 2));
    const auto mouse = [&](QEvent::Type type, const QPointF& point, Qt::MouseButton button, Qt::MouseButtons buttons,
                           Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        QMouseEvent event(type, point, window.mapToGlobal(point.toPoint()), button, buttons, modifiers);
        QCoreApplication::sendEvent(&window, &event);
    };
    mouse(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, start + QPointF(40, 20), Qt::NoButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, start + QPointF(40, 20), Qt::LeftButton, Qt::NoButton);
    if (preview->property("panOffset").value<QVector3D>().length() == 0
        || preview->property("cameraYaw").toDouble() != 35 || preview->property("cameraPitch").toDouble() != 40)
    {
        qCritical() << "Plain left drag must pan without orbiting";
        return false;
    }
    QMetaObject::invokeMethod(preview, "resetCamera");
    const auto pan = [&] { return preview->property("panOffset").value<QVector3D>(); };
    const auto flick = [&](int holdMilliseconds, Qt::KeyboardModifiers modifiers) {
        mouse(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton, modifiers);
        QTest::qWait(holdMilliseconds);
        mouse(QEvent::MouseMove, start + QPointF(40, 20), Qt::NoButton, Qt::LeftButton, modifiers);
        mouse(QEvent::MouseButtonRelease, start + QPointF(40, 20), Qt::LeftButton, Qt::NoButton, modifiers);
    };
    flick(20, Qt::NoModifier);
    const QVector3D released = pan();
    if (!QTest::qWaitFor([&] { return preview->property("slideSpeed").toDouble() == 0; }, 5000)
        || (pan() - released).length() < 1)
    {
        qCritical() << "A quick pan must keep sliding and then stop" << released << pan();
        return false;
    }
    flick(20, Qt::NoModifier);
    mouse(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, start, Qt::LeftButton, Qt::NoButton);
    if (preview->property("slideSpeed").toDouble() != 0)
    {
        qCritical() << "Pressing again must stop the slide";
        return false;
    }
    for (const auto& [hold, modifiers] : {std::pair{250, Qt::KeyboardModifiers(Qt::NoModifier)},
                                          std::pair{20, Qt::KeyboardModifiers(Qt::ShiftModifier)}})
    {
        flick(hold, modifiers);
        if (preview->property("slideSpeed").toDouble() != 0)
        {
            qCritical() << "Slow pans and orbit drags must not slide" << hold << modifiers;
            return false;
        }
    }
    QMetaObject::invokeMethod(preview, "resetCamera");
    mouse(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton, Qt::ShiftModifier);
    mouse(QEvent::MouseMove, start + QPointF(40, 20), Qt::NoButton, Qt::LeftButton, Qt::ShiftModifier);
    mouse(QEvent::MouseButtonRelease, start + QPointF(40, 20), Qt::LeftButton, Qt::NoButton, Qt::ShiftModifier);
    if (preview->property("cameraYaw").toDouble() != 49 || preview->property("cameraPitch").toDouble() != 45
        || preview->property("panOffset").value<QVector3D>().length() != 0)
    {
        qCritical() << "Shift-left drag must orbit without panning" << preview->size() << start;
        return false;
    }
    QWheelEvent wheel(start, window.mapToGlobal(start.toPoint()), {}, {0, 120}, Qt::NoButton, Qt::NoModifier,
                      Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(&window, &wheel);
    if (preview->property("zoomScale").toDouble() >= 1)
        return false;
    const double yawBeforeDoubleClick = preview->property("cameraYaw").toDouble();
    const double zoomBeforeDoubleClick = preview->property("zoomScale").toDouble();
    mouse(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, start, Qt::LeftButton, Qt::NoButton);
    mouse(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonDblClick, start, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, start, Qt::LeftButton, Qt::NoButton);
    if (preview->property("cameraYaw").toDouble() != yawBeforeDoubleClick
        || preview->property("zoomScale").toDouble() != zoomBeforeDoubleClick)
    {
        qCritical() << "Double-clicking must not reset the camera";
        return false;
    }
    QKeyEvent reset(QEvent::KeyPress, Qt::Key_R, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &reset);
    if (preview->property("cameraYaw").toDouble() != 35 || preview->property("zoomScale").toDouble() != 1)
        return false;
    mouse(QEvent::MouseButtonPress, start, Qt::RightButton, Qt::RightButton);
    mouse(QEvent::MouseMove, start + QPointF(25, 10), Qt::NoButton, Qt::RightButton);
    mouse(QEvent::MouseButtonRelease, start + QPointF(25, 10), Qt::RightButton, Qt::NoButton);
    if (preview->property("panOffset").value<QVector3D>().length() == 0
        || preview->property("cameraYaw").toDouble() != 35)
        return false;
    QCoreApplication::sendEvent(&window, &reset);
    QTest::qWait(30);
    window.grabWindow();
    const auto point = geometry.pickRay({5000, 10000, -5000}, {0, -1, 0}, 20000)
                           .value(QStringLiteral("worldPosition"))
                           .value<QVector3D>();
    const auto screen = project(point);
    const auto click = preview->mapToScene(QPointF(screen.x(), screen.y()));
    mouse(QEvent::MouseButtonPress, click, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, click, Qt::LeftButton, Qt::NoButton);
    const auto selected = preview->property("pickedLocation");
    const auto selectedMap = selected.metaType() == QMetaType::fromType<QJSValue>()
                                 ? selected.value<QJSValue>().toVariant().toMap()
                                 : selected.toMap();
    if (!selectedMap.value(QStringLiteral("hit")).toBool()
        || (selectedMap.value(QStringLiteral("worldPosition")).value<QVector3D>() - point).length() > 0.2)
    {
        qCritical() << "Mouse pick was intercepted or mismatched" << preview->size() << screen << selectedMap;
        return false;
    }
    const QSize originalSize = window.size();
    window.showFullScreen();
    QTest::qWait(100);
    root->setSize(window.size());
    QTest::qWait(50);
    window.grabWindow();
    const bool fullscreenFits = window.visibility() == QWindow::FullScreen && terrainFitsCamera(preview, geometry);
    window.showNormal();
    window.resize(originalSize);
    root->setSize(originalSize);
    QTest::qWait(100);
    window.grabWindow();
    return fullscreenFits && terrainFitsCamera(preview, geometry);
}
#endif

#ifdef HMIIOS_TERRAIN_MAP_TEST
static int testTerrainMapWater(QQuickWindow& window, QQuickItem* root, QQuickItem* mapViewport, MapViewModel& map,
                               const QString& outputImage)
{
    if (!QTest::qWaitFor([&] { return window.isExposed(); }, 2000)
        || window.rendererInterface()->graphicsApi() != QSGRendererInterface::OpenGL)
    {
        qWarning() << "Skipping terrain water map rendering: no exposed OpenGL window";
        return 77;
    }
    auto* loader = root->findChild<QQuickItem*>(QStringLiteral("terrain3DLoader"));
    auto* button = root->findChild<QQuickItem*>(QStringLiteral("terrain3DToolButton"));
    QElapsedTimer terrainLoadTimer;
    terrainLoadTimer.start();
    if (!loader || !button || !QMetaObject::invokeMethod(button, "click")
        || !QTest::qWaitFor([&] { return loader->property("status").toInt() == 1; }, 3000))
        return 70;
    auto* preview = qobject_cast<QQuickItem*>(loader->property("item").value<QObject*>());
    auto* geometry = preview ? preview->findChild<TerrainGeometry*>(QStringLiteral("terrainGeometry")) : nullptr;
    if (!geometry)
        return 70;
    const auto capture = [&] {
        const QImage image = window.grabWindow().scaled(window.size());
        const QRectF rectangle(mapViewport->mapToScene(QPointF()), mapViewport->size());
        return image.copy(rectangle.toAlignedRect()).convertToFormat(QImage::Format_RGB32);
    };
    QObject streamingObserver;
    bool streamedLandVisible = false;
    qint64 firstLandMilliseconds = 0;
    QObject::connect(geometry, &TerrainGeometry::landPatchesChanged, &streamingObserver, [&] {
        if (streamedLandVisible || !geometry->busy() || !geometry->landPatchCount() || geometry->generationCount() != 0)
            return;
        const QImage partial = capture();
        int greenPixels = 0;
        for (int y = 0; y < partial.height(); ++y)
            for (int x = 0; x < partial.width(); ++x)
            {
                const QColor color = partial.pixelColor(x, y);
                greenPixels +=
                    color.green() > 20 && color.green() > color.red() * 1.3 && color.green() > color.blue() * 1.3;
            }
        if (greenPixels >= 20)
        {
            streamedLandVisible = true;
            firstLandMilliseconds = terrainLoadTimer.elapsed();
        }
    });
    if (!QTest::qWaitFor([&] { return !geometry->busy() && geometry->generationCount() == 1; }, 60000)
        || !geometry->hasSea() || !geometry->hasInlandWater() || !streamedLandVisible || geometry->landPatchCount() != 0
        || firstLandMilliseconds >= terrainLoadTimer.elapsed())
    {
        qCritical() << "Bundled map must render land patches before complete terrain is ready";
        return 70;
    }
    qInfo() << "First streamed land ms:" << firstLandMilliseconds
            << "Complete terrain ms:" << terrainLoadTimer.elapsed();
    if (!preview->property("perspective").toBool())
    {
        qCritical() << "Bundled-map terrain must start in perspective";
        return 78;
    }
    QTest::qWait(100);
    capture();
    const auto initialPan = preview->property("panOffset").value<QVector3D>();
    QMetaObject::invokeMethod(preview, "panBy", Q_ARG(QVariant, QVariant(8)), Q_ARG(QVariant, QVariant(0)));
    if ((preview->property("panOffset").value<QVector3D>() - initialPan).length() < 0.1)
    {
        qCritical() << "Perspective panning must work on the bundled map";
        return 78;
    }
    QMetaObject::invokeMethod(preview, "resetCamera");
    QTest::qWait(100);
    capture();
    const auto location = geometry->groundPosition(1.285, 103.82);
    const auto position = location.value(QStringLiteral("position")).value<QVector3D>();
    QVariant screenResult;
    if (!location.value(QStringLiteral("visible")).toBool()
        || !QMetaObject::invokeMethod(preview, "projectPoint", Q_RETURN_ARG(QVariant, screenResult),
                                      Q_ARG(QVariant, QVariant::fromValue(position))))
        return 78;
    const auto screen = screenResult.value<QVector3D>();
    QVariant coordinatesResult;
    if (!QMetaObject::invokeMethod(preview, "hudCoordinates", Q_RETURN_ARG(QVariant, coordinatesResult),
                                   Q_ARG(QVariant, QVariant(screen.x())), Q_ARG(QVariant, QVariant(screen.y()))))
        return 78;
    const auto coordinates = coordinatesResult.metaType() == QMetaType::fromType<QJSValue>()
                                 ? coordinatesResult.value<QJSValue>().toVariant().toMap()
                                 : coordinatesResult.toMap();
    QVariant pickResult;
    if (!coordinates.value(QStringLiteral("visible")).toBool()
        || std::abs(coordinates.value(QStringLiteral("latitude")).toDouble() - 1.285) > 0.0001
        || std::abs(coordinates.value(QStringLiteral("longitude")).toDouble() - 103.82) > 0.0001
        || !QMetaObject::invokeMethod(preview, "pickAt", Q_RETURN_ARG(QVariant, pickResult),
                                      Q_ARG(QVariant, QVariant(screen.x())), Q_ARG(QVariant, QVariant(screen.y()))))
    {
        qCritical() << "Perspective projection and HUD coordinates must work on the bundled map" << screen
                    << coordinates;
        return 78;
    }
    const auto picked = pickResult.metaType() == QMetaType::fromType<QJSValue>()
                            ? pickResult.value<QJSValue>().toVariant().toMap()
                            : pickResult.toMap();
    if (!picked.value(QStringLiteral("hit")).toBool())
    {
        qCritical() << "Perspective picking must work on the bundled map" << screen << picked;
        return 78;
    }
    if (!testTerrainCompass(preview, capture))
        return 76;
    if (!testTerrainWater(window, preview, map, root->findChild<QObject*>(QStringLiteral("terrainWavesMenuItem")),
                          capture, false))
        return 71;
    if (!testTerrainRoads(preview, map, capture))
        return 73;
    if (!testTerrainAeroways(preview, map, capture))
        return 73;
    auto* flights = qobject_cast<TestFlightService*>(root->property("flights").value<QObject*>());
    if (!flights || !testTerrainRailwaysAndFlights(preview, map, *flights, capture))
        return 74;
    auto* buses = qobject_cast<TestBusService*>(root->property("buses").value<QObject*>());
    if (!buses || !testTerrainBuses(preview, map, *buses, capture))
        return 75;
    window.resize(1280, 900);
    root->setSize(window.size());
    for (const auto& layer : {std::pair{"main", std::uint64_t(4096)}, std::pair{"minor", std::uint64_t(16384)},
                              std::pair{"motorway", std::uint64_t(65536)}})
    {
        map.setDisplayLayer(layer.second, true);
        auto* road = preview->findChild<TerrainRoadGeometry*>(QStringLiteral("terrainRoadGeometry_")
                                                              + QLatin1String(layer.first));
        if (!road || !QTest::qWaitFor([&] { return !road->busy() && !road->vertexData().isEmpty(); }, 20000))
        {
            qCritical() << "Roads must be ready for the terrain crack regression" << layer.first;
            return 72;
        }
    }
    for (const int view : {0, 1, 2})
    {
        const bool overview = view != 0;
        preview->setProperty("perspective", view == 2);
        const auto focus = geometry->flightPosition(overview ? 1.285 : 1.252, overview ? 103.82 : 103.832, 0)
                               .value(QStringLiteral("position"))
                               .value<QVector3D>();
        preview->setProperty("panOffset", QVariant::fromValue(focus - geometry->terrainCenter()));
        preview->setProperty("zoomScale", overview ? 0.03 : 0.015);
        // Keep the pitch high enough that the sun reflection stays out of this geometry check.
        preview->setProperty("cameraPitch", overview ? 40 : 65);
        preview->setProperty("cameraYaw", overview ? 0 : 35);
        QTest::qWait(150);
        const QImage harbor = capture();
        int landPixels = 0, darkLandPixels = 0, crackPixels = 0;
        const auto isLand = [&](int x, int y) {
            const QColor pixel(harbor.pixel(x, y));
            return pixel.green() >= 40 && pixel.green() > pixel.red() * 1.5 && pixel.green() > pixel.blue() * 1.5;
        };
        for (int y = 0; y < harbor.height(); ++y)
            for (int x = 0; x < harbor.width(); ++x)
            {
                const QColor pixel(harbor.pixel(x, y));
                if (pixel.green() > 16 && pixel.green() > pixel.red() * 1.5 && pixel.green() > pixel.blue() * 1.5)
                {
                    ++landPixels;
                    darkLandPixels += pixel.green() < 40;
                }
                if (x >= 2 && y >= 2 && x < harbor.width() - 2 && y < harbor.height() - 2 && pixel.red() < 12
                    && pixel.green() < 12 && pixel.blue() < 12)
                    crackPixels += (isLand(x - 2, y) && isLand(x + 2, y)) || (isLand(x, y - 2) && isLand(x, y + 2));
            }
        if (!outputImage.isEmpty() && overview && !harbor.save(outputImage))
        {
            qCritical() << "Cannot save terrain map preview image" << outputImage;
            return 72;
        }
        if (landPixels < 10000 || darkLandPixels * 200 > landPixels || crackPixels * 1000 > landPixels)
        {
            qCritical() << "Terrain must not show dark spikes or cracks" << view << landPixels << darkLandPixels
                        << crackPixels;
            return 72;
        }
    }
    const auto reservoirFocus =
        geometry->flightPosition(1.37, 103.81, 0).value(QStringLiteral("position")).value<QVector3D>();
    preview->setProperty("perspective", false);
    preview->setProperty("panOffset", QVariant::fromValue(reservoirFocus - geometry->terrainCenter()));
    preview->setProperty("zoomScale", 0.01);
    preview->setProperty("cameraPitch", 88);
    preview->setProperty("cameraYaw", 0);
    auto* waterAnimation = preview->findChild<OceanFftTexture*>(QStringLiteral("waterAnimation"));
    if (!waterAnimation)
        return 72;
    waterAnimation->setRunning(false);
    QTest::qWait(150);
    const QImage withoutLandUse = capture();
    map.setDisplayLayer(1ULL << 6, true);
    auto* landUse = preview->findChild<TerrainLandUseGeometry*>(QStringLiteral("terrainLandUseGeometry"));
    if (!landUse
        || !QTest::qWaitFor([&] { return landUse->generationCount() > 0 || !landUse->errorString().isEmpty(); }, 45000)
        || !landUse->errorString().isEmpty() || landUse->vertexData().isEmpty())
    {
        qCritical() << "Bundled land-use data must render on the real terrain"
                    << (landUse ? landUse->errorString() : QStringLiteral("geometry not found"));
        return 72;
    }
    QTest::qWait(150);
    const QImage landUseImage = capture();
    if (withoutLandUse.isNull() || landUseImage.isNull() || withoutLandUse.size() != landUseImage.size())
    {
        qCritical() << "Cannot capture the bundled land-use overlay";
        return 72;
    }
    int changedPixels = 0;
    for (int y = 0; y < landUseImage.height(); ++y)
        for (int x = 0; x < landUseImage.width(); ++x)
        {
            const QColor before = withoutLandUse.pixelColor(x, y);
            const QColor after = landUseImage.pixelColor(x, y);
            changedPixels += std::abs(before.red() - after.red()) + std::abs(before.green() - after.green())
                                 + std::abs(before.blue() - after.blue())
                             > 60;
        }
    if (changedPixels < 1000 || (!outputImage.isEmpty() && !landUseImage.save(outputImage)))
    {
        qCritical() << "Bundled land-use overlay must change the rendered view" << changedPixels;
        return 72;
    }
    // Opposite orthographic views show the same flat ground, so their average colours differ widely only if
    // the sun washes it out.
    const auto meanColor = [&](int yaw) {
        preview->setProperty("cameraYaw", yaw);
        QTest::qWait(150);
        const QImage image = capture();
        const QRect area = image.rect().adjusted(200, 100, -200, -100);
        double red = 0, green = 0, blue = 0;
        for (int y = area.top(); y <= area.bottom(); ++y)
            for (int x = area.left(); x <= area.right(); ++x)
            {
                const QColor pixel = image.pixelColor(x, y);
                red += pixel.red();
                green += pixel.green();
                blue += pixel.blue();
            }
        return QVector3D(red, green, blue) / std::max(1, area.width() * area.height());
    };
    preview->setProperty("panOffset", QVariant::fromValue(QVector3D()));
    preview->setProperty("zoomScale", 0.6);
    // Above the reflection range, so only the draw order could change colours between yaws.
    preview->setProperty("cameraPitch", 45);
    const QVector3D reference = meanColor(330);
    for (int yaw : {60, 150, 240})
    {
        const QVector3D color = meanColor(yaw);
        if ((color - reference).length() > 10)
        {
            qCritical() << "Terrain colours must not change with the camera yaw" << yaw << reference << color;
            return 72;
        }
    }
    preview->setProperty("panOffset", QVariant::fromValue(reservoirFocus - geometry->terrainCenter()));
    preview->setProperty("zoomScale", 0.01);
    preview->setProperty("cameraPitch", 88);
    preview->setProperty("cameraYaw", 0);
    QTest::qWait(150);
    auto* forest = findVisualItem(preview, QStringLiteral("terrainLandUseType_forest"));
    if (!forest || !forest->property("checked").toBool() || !QMetaObject::invokeMethod(forest, "click"))
    {
        qCritical() << "The bundled land-use legend must offer a forest toggle";
        return 72;
    }
    QTest::qWait(150);
    const QImage withoutForest = capture();
    if (withoutForest.isNull() || withoutForest.size() != landUseImage.size())
    {
        qCritical() << "Cannot capture the filtered land-use overlay";
        return 72;
    }
    int forestPixels = 0;
    for (int y = 0; y < withoutForest.height(); ++y)
        for (int x = 0; x < withoutForest.width(); ++x)
        {
            const QColor before = landUseImage.pixelColor(x, y);
            const QColor after = withoutForest.pixelColor(x, y);
            const int change = std::abs(before.red() - after.red()) + std::abs(before.green() - after.green())
                               + std::abs(before.blue() - after.blue());
            forestPixels += change > 60;
        }
    const auto waterUnchanged = [&](const QImage& before, const QImage& after) {
        int waterPixels = 0;
        int changedWaterPixels = 0;
        for (int y = 30; y < before.height() - 100; ++y)
            for (int x = 30; x < before.width() - 200; ++x)
            {
                const QColor baseline = withoutLandUse.pixelColor(x, y);
                if (baseline.green() <= 35 || baseline.blue() <= baseline.green() * 1.2
                    || baseline.green() <= baseline.red() * 1.5)
                    continue;
                const QColor first = before.pixelColor(x, y);
                const QColor second = after.pixelColor(x, y);
                const int change = std::abs(first.red() - second.red()) + std::abs(first.green() - second.green())
                                   + std::abs(first.blue() - second.blue());
                ++waterPixels;
                changedWaterPixels += change > 12;
            }
        if (waterPixels < 1000 || changedWaterPixels * 1000 > waterPixels)
        {
            qCritical() << "Land-use filtering must not recolor static water" << waterPixels << changedWaterPixels;
            return false;
        }
        return true;
    };
    if (!waterUnchanged(landUseImage, withoutForest))
        return 72;
    if (forestPixels < 1000 || !QMetaObject::invokeMethod(forest, "click"))
    {
        qCritical() << "The forest toggle must change the bundled map" << forestPixels;
        return 72;
    }
    for (const QVariant& entry : landUse->typeLegend())
        landUse->setTypeVisible(entry.toMap().value(QStringLiteral("type")).toString(), false);
    QTest::qWait(150);
    const QImage withoutTypes = capture();
    if (withoutTypes.isNull() || withoutTypes.size() != landUseImage.size()
        || !waterUnchanged(landUseImage, withoutTypes))
        return 72;
    return 0;
}
#endif

#ifdef HMIIOS_ENABLE_3D_TERRAIN
static bool testTerrainFxaa(QQuickItem* root, QQuickItem* preview, const std::function<QImage()>& capture)
{
    auto* config = qobject_cast<TestConfigService*>(root->property("configuration").value<QObject*>());
    auto* view = preview->findChild<QObject*>(QStringLiteral("terrainPreviewView"));
    auto* scene = view ? qobject_cast<QQuick3DObject*>(view->property("scene").value<QObject*>()) : nullptr;
    auto* animation = preview->findChild<OceanFftTexture*>(QStringLiteral("waterAnimation"));
    if (!config || !scene || !animation)
        return false;
    QQmlComponent component(qmlEngine(preview));
    component.setData(R"(
        import QtQuick
        import QtQuick3D
        Model {
            source: "#Cube"
            y: 50
            materials: DefaultMaterial {
                lighting: DefaultMaterial.NoLighting
                diffuseColor: "white"
            }
        }
    )",
                      QUrl());
    std::unique_ptr<QObject> edgeObject(component.create());
    auto* edge = qobject_cast<QQuick3DObject*>(edgeObject.get());
    if (!edge)
    {
        qCritical() << "Cannot create FXAA test geometry" << component.errors();
        return false;
    }
    edge->setParentItem(scene);
    const auto target = preview->property("cameraTarget").value<QVector3D>();
    edge->setProperty("x", target.x());
    edge->setProperty("z", target.z());
    const auto zoom = preview->property("zoomScale");
    const auto running = animation->property("running");
    animation->setProperty("running", false);
    preview->setProperty("zoomScale", 0.02);
    QTest::qWait(150);
    capture();
    const QImage off = capture();
    if (!config->setValue(QStringLiteral("display"), QStringLiteral("terrainAntialiasing"), QStringLiteral("1")))
        return false;
    QTest::qWait(150);
    capture();
    const QImage fxaa = capture();
    if (!config->setValue(QStringLiteral("display"), QStringLiteral("terrainAntialiasing"), QStringLiteral("0")))
        return false;
    QTest::qWait(150);
    capture();
    const QImage restored = capture();
    preview->setProperty("zoomScale", zoom);
    animation->setProperty("running", running);
    if (off.isNull() || fxaa.size() != off.size() || restored.size() != off.size())
        return false;

    int smoothedEdges = 0;
    for (int y = 2; y < off.height() - 2; ++y)
        for (int x = 2; x < off.width() - 2; ++x)
        {
            const QColor before = off.pixelColor(x, y);
            const QColor after = fxaa.pixelColor(x, y);
            const QColor again = restored.pixelColor(x, y);
            const auto difference = [](const QColor& a, const QColor& b) {
                return std::max(
                    {std::abs(a.red() - b.red()), std::abs(a.green() - b.green()), std::abs(a.blue() - b.blue())});
            };
            if (difference(before, after) <= 5 || difference(before, again) > 2)
                continue;
            if (!((before.value() > 210 && after.value() < before.value() - 5)
                  || (before.value() < 130 && after.value() > before.value() + 5)))
                continue;
            bool bright = false;
            bool dark = false;
            for (int dy = -2; dy <= 2; ++dy)
                for (int dx = -2; dx <= 2; ++dx)
                {
                    const QColor neighbor = off.pixelColor(x + dx, y + dy);
                    bright |= neighbor.red() > 210 && neighbor.green() > 210 && neighbor.blue() > 210;
                    dark |= neighbor.value() < 130;
                }
            smoothedEdges += bright && dark;
        }
    if (smoothedEdges < 20)
    {
        qCritical() << "FXAA must smooth rendered high-contrast edges and turning it off must restore them"
                    << smoothedEdges;
        return false;
    }
    return true;
}

static bool testTerrainAmbientOcclusion(QQuickItem* preview, QObject* menuItem, const std::function<QImage()>& capture)
{
    auto* environment = preview->findChild<QObject*>(QStringLiteral("terrainSceneEnvironment"));
    auto* light = preview->findChild<QObject*>(QStringLiteral("terrainSunLight"));
    auto* view = preview->findChild<QObject*>(QStringLiteral("terrainPreviewView"));
    auto* scene = view ? qobject_cast<QQuick3DObject*>(view->property("scene").value<QObject*>()) : nullptr;
    if (!environment || !light || !scene || !menuItem || !menuItem->property("checked").toBool()
        || !environment->property("aoEnabled").toBool())
    {
        qCritical() << "Terrain ambient occlusion must be enabled";
        return false;
    }
    QQmlComponent component(qmlEngine(preview));
    component.setData(R"(
        import QtQuick
        import QtQuick3D
        Model {
            source: "#Cube"
            y: 50
            materials: CustomMaterial {
                fragmentShader: "qrc:/hmiios2014/shaders/building.frag"
                property color wallColor: "#40a0d0"
                property color roofColor: "#40a0d0"
                property color edgeColor: "#40a0d0"
            }
        }
    )",
                      QUrl());
    std::unique_ptr<QObject> occluder(component.create());
    auto* model = qobject_cast<QQuick3DObject*>(occluder.get());
    if (!model)
    {
        qCritical() << "Cannot create AO test building" << component.errors();
        return false;
    }
    model->setParentItem(scene);
    const auto target = preview->property("cameraTarget").value<QVector3D>();
    model->setProperty("x", target.x());
    model->setProperty("z", target.z());
    const double zoom = preview->property("zoomScale").toDouble();
    preview->setProperty("zoomScale", 0.02);
    QTest::qWait(100);
    capture();
    const QImage shaded = capture();
    if (!QMetaObject::invokeMethod(menuItem, "click") || menuItem->property("checked").toBool()
        || environment->property("aoEnabled").toBool())
    {
        qCritical() << "The AO menu option must disable ambient occlusion immediately";
        return false;
    }
    QTest::qWait(100);
    capture();
    const QImage unshaded = capture();
    const QColor ambient = light->property("ambientColor").value<QColor>();
    light->setProperty("ambientColor", QColor(Qt::black));
    QTest::qWait(100);
    capture();
    const QImage withoutFill = capture();
    light->setProperty("ambientColor", ambient);
    if (!QMetaObject::invokeMethod(menuItem, "click") || !menuItem->property("checked").toBool()
        || !environment->property("aoEnabled").toBool())
    {
        qCritical() << "The AO menu option must enable ambient occlusion immediately";
        return false;
    }
    preview->setProperty("zoomScale", zoom);
    int darkenedPixels = 0;
    int filledWallPixels = 0;
    for (int y = 0; y < shaded.height(); ++y)
        for (int x = 0; x < shaded.width(); ++x)
        {
            const QColor before = unshaded.pixelColor(x, y);
            const QColor after = shaded.pixelColor(x, y);
            const QColor unfilled = withoutFill.pixelColor(x, y);
            if (before.blue() > before.green() * 1.1 && before.green() > before.red() * 1.5 && before.green() >= 60
                && unfilled.value() < 60 && before.green() - unfilled.green() > 20)
                ++filledWallPixels;
            if (before.green() > before.red() * 1.5 && before.green() > before.blue() * 1.25
                && after.green() > after.red() * 1.5 && after.green() > after.blue() * 1.25
                && before.green() - after.green() > 5)
                ++darkenedPixels;
        }
    if (darkenedPixels < 20)
    {
        qCritical() << "Ambient occlusion must visibly shade the ground around a building" << darkenedPixels;
        return false;
    }
    if (filledWallPixels < 20)
    {
        qCritical() << "Ambient fill must keep unlit building walls from rendering nearly black" << filledWallPixels;
        return false;
    }
    return true;
}
#endif

#ifdef HMIIOS_TERRAIN_MAP_TEST
static int benchmarkTerrainBuildingLabels(QQuickWindow& window, QQuickItem* preview, TerrainGeometry* terrain,
                                          TestController& controller, MapViewModel& map)
{
    LayerParser::Options options;
    options.baseProperty = terrain->sceneMapProperty();
    ShapefileLayerParser parser("./sgMap/singapore.osm-buildings");
    auto buildings = std::make_shared<const LayerGeometry>(parser.parse(options));
    std::map<std::pair<int, int>, std::pair<int, const Label*>> cells;
    int named = 0;
    for (const auto& label : buildings->labels)
    {
        if (label.text.empty() || !std::isfinite(label.longitude) || !std::isfinite(label.latitude))
            continue;
        ++named;
        const auto key = std::pair{int(std::floor(label.longitude / 0.002)), int(std::floor(label.latitude / 0.002))};
        auto& cell = cells[key];
        ++cell.first;
        cell.second = &label;
    }
    const Label* focus = nullptr;
    int densest = 0;
    for (const auto& [key, cell] : cells)
    {
        Q_UNUSED(key);
        if (cell.first > densest
            && terrain->groundPosition(cell.second->latitude, cell.second->longitude)
                   .value(QStringLiteral("visible"))
                   .toBool())
        {
            densest = cell.first;
            focus = cell.second;
        }
    }
    if (!focus || named < 1000)
    {
        qCritical() << "Building-label benchmark requires the bundled named buildings";
        return 1;
    }
    const auto location =
        terrain->groundPosition(focus->latitude, focus->longitude).value(QStringLiteral("position")).value<QVector3D>();
    controller.setBuildingGeometry(buildings);
    map.setDisplayMask((1ULL << 10) | (1ULL << 8));
    window.resize(1600, 900);
    QTest::qWait(300);
    preview->setProperty("panOffset", QVariant::fromValue(location - terrain->terrainCenter()));
    preview->setProperty("zoomScale",
                         preview->property("zoomScale").toDouble() * preview->property("mapScale").toDouble() / 0.8);
    if (!QTest::qWaitFor([&] { return !terrain->buildingsLoading(); }, 120000))
    {
        qCritical() << "Building-label benchmark timed out waiting for building data";
        return 1;
    }
    qInfo() << "Building-label benchmark:" << named << "named labels; densest 0.002-degree cell" << densest << "; focus"
            << focus->latitude << focus->longitude;
    for (const double pitch : {40.0, 10.0})
    {
        preview->setProperty("cameraPitch", pitch);
        for (const bool enabled : {false, true})
        {
            map.setDisplayLayer(1ULL << 11, enabled);
            for (const bool moving : {false, true})
            {
                preview->setProperty("cameraYaw", 35.0);
                QTest::qWait(500);
                QElapsedTimer elapsed;
                std::vector<double> intervals;
                qint64 lastFrame = 0;
                int frames = 0;
                const int startQueries = controller.buildingLabelQueries();
                const auto connection = QObject::connect(&window, &QQuickWindow::frameSwapped, &window, [&] {
                    const qint64 now = elapsed.nsecsElapsed();
                    if (lastFrame)
                        intervals.push_back((now - lastFrame) / 1000000.0);
                    lastFrame = now;
                    ++frames;
                });
                QTimer tick;
                QObject::connect(&tick, &QTimer::timeout, &window, [&] {
                    if (moving)
                        preview->setProperty("cameraYaw", 35.0 + elapsed.elapsed() * 0.003);
                    window.update();
                });
                elapsed.start();
                tick.start(16);
                QTest::qWait(3000);
                tick.stop();
                const double seconds = elapsed.elapsed() / 1000.0;
                QObject::disconnect(connection);
                if (intervals.empty() || seconds <= 0)
                {
                    qCritical() << "No frames presented during building-label benchmark";
                    return 1;
                }
                std::sort(intervals.begin(), intervals.end());
                const auto p95 = intervals[std::min(intervals.size() - 1, intervals.size() * 95 / 100)];
                const auto count =
                    preview->property("buildingLabelCandidates").value<QJSValue>().toVariant().toList().size();
                qInfo() << "pitch" << pitch << "labels" << (enabled ? "on" : "off")
                        << (moving ? "moving" : "stationary") << "fps" << frames / seconds << "p95-ms" << p95
                        << "candidates" << count << "queries" << controller.buildingLabelQueries() - startQueries;
            }
        }
    }
    return 0;
}
#endif

static int testTerrainPreview(QQuickWindow& window, QQuickItem* root, QQuickItem* mapViewport,
                              TestController& controller, const QString& outputImage)
{
    const auto resizeRoot = [&window, root] { root->setSize(window.size()); };
    QObject::connect(&window, &QQuickWindow::widthChanged, root, resizeRoot);
    QObject::connect(&window, &QQuickWindow::heightChanged, root, resizeRoot);
    resizeRoot();
    if (!QTest::qWaitFor([&] { return window.isExposed(); }, 2000)
        || window.rendererInterface()->graphicsApi() != QSGRendererInterface::OpenGL)
    {
        qWarning() << "Skipping terrain preview rendering: no exposed OpenGL window";
        return 77;
    }
    resizeRoot();
    auto* loader = root->findChild<QQuickItem*>(QStringLiteral("terrain3DLoader"));
    auto* button = root->findChild<QQuickItem*>(QStringLiteral("terrain3DToolButton"));
    auto* fpsStatus = root->findChild<QObject*>(QStringLiteral("renderFpsStatus"));
    auto* toolbar = root->findChild<QQuickItem*>(QStringLiteral("sideToolbar"));
    auto* wireframeToggle =
        toolbar ? toolbar->findChild<QQuickItem*>(QStringLiteral("terrainWireframeToggle")) : nullptr;
    auto* projectionToggle =
        toolbar ? toolbar->findChild<QQuickItem*>(QStringLiteral("terrainPerspectiveToggle")) : nullptr;
    auto* resetButton = toolbar ? toolbar->findChild<QQuickItem*>(QStringLiteral("terrainResetButton")) : nullptr;
    if (!wireframeToggle || !projectionToggle || !resetButton || wireframeToggle->isVisible()
        || projectionToggle->isVisible() || resetButton->isVisible())
    {
        qCritical() << "Terrain sidebar controls must be hidden in 2D mode";
        return 50;
    }
    if (!root->property("terrain3DSupported").toBool() || !loader || !button || !button->isVisible() || !fpsStatus
        || fpsStatus->property("renderFps").toInt() != controller.fps() || loader->property("active").toBool()
        || !mapViewport->isVisible())
    {
        qCritical() << "3D must be available but inactive at startup";
        return 50;
    }
    const auto capture = [&] {
        const QImage image = window.grabWindow().scaled(window.size());
        const QRectF rectangle(mapViewport->mapToScene(QPointF()), mapViewport->size());
        return image.copy(rectangle.toAlignedRect()).convertToFormat(QImage::Format_RGB32);
    };
    const QImage baseline = capture();
    const auto* inactiveMap = qobject_cast<TestMapRenderer*>(mapViewport);
    const int initialMapEvents = inactiveMap ? inactiveMap->navigationEvents : -1;
    auto* mapState = root->property("map").value<MapViewModel*>();
    const auto initialMask = mapState ? mapState->displayMask() : 0;
    if (baseline.isNull())
        return 51;
    for (int iteration = 0; iteration < 2; ++iteration)
    {
        if (!QMetaObject::invokeMethod(button, "click")
            || !QTest::qWaitFor([&] { return loader->property("status").toInt() == 1; }, 3000))
        {
            qCritical() << "3D preview failed to load";
            return 52;
        }
        auto* preview = qobject_cast<QQuickItem*>(loader->property("item").value<QObject*>());
        if (!preview || preview->objectName() != QStringLiteral("terrainPreview") || mapViewport->isVisible())
        {
            qCritical() << "3D preview must replace, not overlay, the 2D map";
            return 53;
        }
        auto* sceneView = preview->findChild<QObject*>(QStringLiteral("terrainPreviewView"));
        auto* perspectiveCamera = preview->findChild<QObject*>(QStringLiteral("terrainPerspectiveCamera"));
        if (!preview->property("perspective").toBool() || !projectionToggle
            || !projectionToggle->property("checked").toBool() || !sceneView || !perspectiveCamera
            || sceneView->property("camera").value<QObject*>() != perspectiveCamera)
        {
            qCritical() << "Terrain must open with the perspective camera selected";
            return 53;
        }
        if (!wireframeToggle->isVisible() || !projectionToggle->isVisible() || !resetButton->isVisible()
            || preview->findChild<QObject*>(QStringLiteral("terrainControls"))
            || sceneView->property("height").toDouble() != preview->height()
            || !QMetaObject::invokeMethod(wireframeToggle, "click") || !preview->property("wireframe").toBool())
        {
            qCritical() << "Terrain controls must move to the sidebar and release the bottom viewport space";
            return 53;
        }
        preview->setProperty("wireframe", false);
        if (wireframeToggle->property("checked").toBool() || !QMetaObject::invokeMethod(projectionToggle, "click")
            || preview->property("perspective").toBool()
            || sceneView->property("camera").value<QObject*>() == perspectiveCamera
            || !QMetaObject::invokeMethod(projectionToggle, "click") || !preview->property("perspective").toBool())
        {
            qCritical() << "Sidebar wireframe and perspective toggles must stay synchronized with terrain";
            return 53;
        }
        preview->setProperty("cameraYaw", 99.0);
        preview->setProperty("cameraPitch", 17.0);
        preview->setProperty("cameraRoll", 12.0);
        preview->setProperty("zoomScale", 0.5);
        preview->setProperty("panOffset", QVariant::fromValue(QVector3D(1200, 0, 840)));
        if (!QMetaObject::invokeMethod(resetButton, "click") || preview->property("cameraYaw").toDouble() != 35
            || preview->property("cameraPitch").toDouble() != 40 || preview->property("cameraRoll").toDouble() != 0
            || preview->property("zoomScale").toDouble() != 1
            || preview->property("panOffset").value<QVector3D>() != QVector3D())
        {
            qCritical() << "Sidebar reset must restore the terrain camera";
            return 53;
        }
        auto* seaMaterial = preview->findChild<QObject*>(QStringLiteral("terrainSeaMaterial"));
        auto* inlandMaterial = preview->findChild<QObject*>(QStringLiteral("terrainInlandWaterMaterial"));
        auto* underLandMaterial = preview->findChild<QObject*>(QStringLiteral("terrainWaterUnderLandMaterial"));
        if (!seaMaterial || !inlandMaterial || !underLandMaterial
            || std::abs(seaMaterial->property("waterOpacity").toFloat() - 0.92) > 0.005
            || std::abs(inlandMaterial->property("waterOpacity").toFloat() - 0.78) > 0.005
            || !underLandMaterial->property("vertexShader").toUrl().isEmpty())
        {
            qCritical() << "3D water must use FFT materials without an animated under-land shader";
            return 53;
        }
        preview->setProperty("seaOpacity", 0.50);
        preview->setProperty("inlandWaterOpacity", 0.40);
        if (std::abs(seaMaterial->property("waterOpacity").toFloat() - 0.50) > 0.005
            || std::abs(inlandMaterial->property("waterOpacity").toFloat() - 0.40) > 0.005)
        {
            qCritical() << "Water opacity must update explicitly";
            return 53;
        }
        preview->setProperty("seaOpacity", 0.92);
        preview->setProperty("inlandWaterOpacity", 0.78);
        QTest::qWait(100);
#ifdef HMIIOS_ENABLE_3D_TERRAIN
        auto* geometry = preview->findChild<TerrainGeometry*>(QStringLiteral("terrainGeometry"));
        if (!geometry || !QTest::qWaitFor([&] { return !geometry->busy() && geometry->generationCount() == 1; }, 20000)
            || !geometry->errorString().isEmpty() || !geometry->mesh() || geometry->mesh()->vertices().size() < 1000
            || geometry->indexData().size() != qsizetype(geometry->mesh()->indices().size() * 4)
            || geometry->vertexData().size() != qsizetype(geometry->mesh()->vertices().size() * 32)
            || !geometry->hasSea() || geometry->stride() != 32 || geometry->attributeCount() != 4
            || geometry->attribute(3).semantic != QQuick3DGeometry::Attribute::IndexSemantic
            || geometry->attribute(3).componentType != QQuick3DGeometry::Attribute::U32Type
            || geometry->boundsMin() != geometry->mesh()->boundsMinimum()
            || geometry->boundsMax() != geometry->mesh()->boundsMaximum())
        {
            qCritical() << "The preview must use the generated indexed terrain and its actual bounds";
            return 60;
        }
#ifdef HMIIOS_TERRAIN_MAP_TEST
        if (QCoreApplication::arguments().contains(QStringLiteral("--benchmark-building-labels")))
            return benchmarkTerrainBuildingLabels(window, preview, geometry, controller, *mapState);
#endif
        auto* landMaterial = preview->findChild<QObject*>(QStringLiteral("terrainLandMaterial"));
        auto* landEdges = preview->findChild<QObject*>(QStringLiteral("terrainLandEdgesModel"));
        auto* underLand = preview->findChild<QObject*>(QStringLiteral("terrainWaterUnderLandModel"));
        const auto& landMesh = *geometry->mesh();
        const auto& landIndices = landMesh.indices();
        const auto point = (landMesh.vertices()[landIndices[0]].position + landMesh.vertices()[landIndices[1]].position
                            + landMesh.vertices()[landIndices[2]].position)
                           / 3;
        const auto landPick = geometry->pickRay(point + QVector3D(0, 100, 0), {0, -1, 0}, 200);
        const QVariant originalPitch = preview->property("cameraPitch");
        preview->setProperty("cameraPitch", 40);
        const bool glossHidden = landMaterial && landMaterial->property("sunGloss").toFloat() == 0;
        preview->setProperty("cameraPitch", 27.5);
        const float fadingGloss = landMaterial ? landMaterial->property("sunGloss").toFloat() : 0;
        preview->setProperty("cameraPitch", 5);
        if (!glossHidden || fadingGloss <= 0 || fadingGloss >= 1 || !landMaterial || !landEdges || !underLand
            || !landEdges->property("visible").toBool()
            || !underLand->property("visible").toBool() || geometry->landEdgeGeometry()->vertexData().isEmpty()
            || landMaterial->property("baseColor").value<QColor>().alphaF() <= 0
            || landMaterial->property("baseColor").value<QColor>().alphaF() >= 1
            || landMaterial->property("glossRoughness").toFloat() > 0.25f
            || landMaterial->property("sunGloss").toFloat() != 1
            || landPick.value(QStringLiteral("surface")) != QStringLiteral("land")
            || std::abs(landPick.value(QStringLiteral("elevationMetres")).toDouble() - 3) > 0.001)
        {
            qCritical() << "The preview must render and pick the raised land board, glossy only below 40 degrees"
                        << landPick;
            return 60;
        }
        preview->setProperty("cameraPitch", originalPitch);
        if (iteration == 0)
        {
            auto* animation = preview->findChild<QObject*>(QStringLiteral("waterAnimation"));
            if (!animation)
                return 60;
            animation->setProperty("running", false);
            QTest::qWait(100);
            const QImage withWater = capture();
            underLand->setProperty("visible", false);
            QTest::qWait(100);
            const QImage withoutWater = capture();
            underLand->setProperty("visible", true);
            animation->setProperty("running", true);
            int changedPixels = 0;
            for (int y = 0; y < withWater.height(); ++y)
                for (int x = 0; x < withWater.width(); ++x)
                {
                    const QColor a = withWater.pixelColor(x, y);
                    const QColor b = withoutWater.pixelColor(x, y);
                    if (std::abs(a.red() - b.red()) + std::abs(a.green() - b.green()) + std::abs(a.blue() - b.blue())
                        > 15)
                        ++changedPixels;
                }
            if (changedPixels < 100)
            {
                qCritical() << "Water beneath the translucent land must be visible" << changedPixels;
                return 60;
            }
        }
        window.grabWindow();
        if (!terrainFitsCamera(preview, *geometry))
        {
            qCritical() << "The actual rendered projection must frame all terrain surfaces";
            return 60;
        }
        if (iteration == 0
            && !testTerrainAmbientOcclusion(
                preview, root->findChild<QObject*>(QStringLiteral("terrainAmbientOcclusionMenuItem")), capture))
            return 60;
        const auto snapshot = geometry->mesh();
        const QByteArray vertices = geometry->vertexData();
        const QByteArray indices = geometry->indexData();
        int geometryChanges = 0;
        for (size_t i = 0; i < snapshot->vertices().size(); ++i)
        {
            float packed[8];
            std::memcpy(packed, vertices.constData() + i * sizeof(packed), sizeof(packed));
            if (QVector3D(packed[0], packed[1], packed[2]) != snapshot->vertices()[i].position
                || QVector3D(packed[3], packed[4], packed[5]) != snapshot->vertices()[i].normal
                || QVector2D(packed[6], packed[7]) != snapshot->textureCoordinates()[i])
            {
                qCritical() << "GPU vertex records must preserve positions, normals and UVs";
                return 61;
            }
        }
#endif
        const QImage scene = capture();
        const auto* canvas = preview->findChild<QQuickItem*>(QStringLiteral("terrainPreviewView"));
        const int canvasPixels = int(canvas->width() * canvas->height());
#ifdef HMIIOS_ENABLE_3D_TERRAIN
        // Initial asynchronous buffers must reach the renderer before tracking cache invalidation.
        QCoreApplication::processEvents();
        const auto connection =
            QObject::connect(geometry, &QQuick3DGeometry::geometryChanged, preview, [&] { ++geometryChanges; });
#endif
        int greenPixels = 0;
        int navyPixels = 0;
        int inlandWaterPixels = 0;
        for (int y = 0; y < scene.height(); ++y)
            for (int x = 0; x < scene.width(); ++x)
            {
                const QColor pixel = scene.pixelColor(x, y);
                greenPixels +=
                    pixel.green() > 35 && pixel.green() > pixel.red() * 1.5 && pixel.green() > pixel.blue() * 1.25;
                navyPixels += pixel.red() < 15 && pixel.green() < 30 && pixel.blue() > 30;
                inlandWaterPixels +=
                    pixel.green() > 30 && pixel.blue() > pixel.green() * 1.3 && pixel.green() > pixel.red() * 2;
            }
        if (greenPixels < canvasPixels / 50 || navyPixels < canvasPixels / 50)
        {
            qCritical() << "3D mesh/background not rendered:" << greenPixels << navyPixels;
            return 54;
        }
#ifdef HMIIOS_ENABLE_3D_TERRAIN
        if (geometry->hasInlandWater() && inlandWaterPixels < canvasPixels / 20000)
        {
            qCritical() << "The inland-water geometry must render its distinct material" << inlandWaterPixels;
            return 54;
        }
        if (iteration == 0 && !testTerrainCompass(preview, capture))
            return 76;
        if (iteration == 0
            && (!mapState
                || !testTerrainWater(window, preview, *mapState,
                                     root->findChild<QObject*>(QStringLiteral("terrainWavesMenuItem")), capture)))
            return 69;
        if (iteration == 0 && (!mapState || !testTerrainRoads(preview, *mapState, capture)))
            return 73;
        if (iteration == 0 && mapState)
        {
            const auto mask = mapState->displayMask();
            const auto zoom = preview->property("zoomScale");
            const auto pan = preview->property("panOffset");
            const auto center = geometry->groundPosition(1.35059, 103.84810);
            if (!center.value(QStringLiteral("visible")).toBool())
                return 78;
            const auto position = center.value(QStringLiteral("position")).value<QVector3D>();
            preview->setProperty("panOffset", QVariant::fromValue(position - geometry->terrainCenter()));
            preview->setProperty("zoomScale", zoom.toDouble() * preview->property("mapScale").toDouble() / 0.8);
            controller.setBuildingLabels({QVariantMap{{QStringLiteral("latitude"), 1.35059},
                                                      {QStringLiteral("longitude"), 103.84810},
                                                      {QStringLiteral("text"), QStringLiteral("Building label")}},
                                          QVariantMap{{QStringLiteral("latitude"), 1.35059},
                                                      {QStringLiteral("longitude"), 103.85810},
                                                      {QStringLiteral("text"), QStringLiteral("Distant building")}}});
            mapState->setDisplayLayer(1ULL << 10, true);
            mapState->setDisplayLayer(1ULL << 11, false);
            auto* labelItem = preview->findChild<TerrainBuildingLabelItem*>(QStringLiteral("terrainBuildingLabels"));
            if (!labelItem)
                return 78;
            const auto label = [&] {
                for (const auto& entry : labelItem->labels())
                    if (entry.toMap().value(QStringLiteral("labelText")).toString() == QStringLiteral("Building label"))
                        return true;
                return false;
            };
            const auto labelRendered = [&] {
                mapState->setDisplayLayer(1ULL << 11, false);
                QTest::qWait(150);
                const QImage withoutLabel = capture();
                mapState->setDisplayLayer(1ULL << 11, true);
                if (!QTest::qWaitFor(label, 5000))
                    return false;
                QTest::qWait(150);
                const QImage withLabel = capture();
                QVariant projected;
                if (!QMetaObject::invokeMethod(preview, "projectPoint", Q_RETURN_ARG(QVariant, projected),
                                               Q_ARG(QVariant, QVariant::fromValue(position))))
                    return false;
                const auto screen = projected.value<QVector3D>();
                const QRect labelArea(int(screen.x()) + 8, int(screen.y()) - 12, 120, 26);
                const auto area = labelArea.intersected(withLabel.rect()).intersected(withoutLabel.rect());
                int brightened = 0;
                for (int y = area.top(); y <= area.bottom(); ++y)
                    for (int x = area.left(); x <= area.right(); ++x)
                    {
                        const auto before = withoutLabel.pixelColor(x, y);
                        const auto after = withLabel.pixelColor(x, y);
                        if (after.red() > 200 && after.green() > 200 && after.blue() > 200
                            && after.red() > before.red() + 30)
                            ++brightened;
                    }
                if (brightened < 5)
                    qCritical() << "Building labels must render near their projected position" << screen << brightened
                                << area;
                return brightened >= 5;
            };
            if (!labelRendered())
                return 78;
            preview->setProperty("perspective", false);
            if (!labelRendered())
            {
                return 78;
            }
            preview->setProperty("perspective", true);
            preview->setProperty("cameraYaw", 75.0);
            preview->setProperty("panOffset",
                                 QVariant::fromValue(position - geometry->terrainCenter() + QVector3D(80, 0, 80)));
            if (!labelRendered())
                return 78;
            preview->setProperty("cameraYaw", 35.0);
            preview->setProperty("panOffset", QVariant::fromValue(position - geometry->terrainCenter()));
            mapState->setDisplayLayer(1ULL << 11, false);
            if (!QTest::qWaitFor([&] { return labelItem->labels().isEmpty(); }, 5000))
            {
                qCritical() << "The partial buildings filter must hide labels";
                return 78;
            }
            mapState->setDisplayLayer(1ULL << 10, false);
            mapState->setDisplayLayer(1ULL << 10, true);
            mapState->setDisplayLayer(1ULL << 11, true);
            if (!QTest::qWaitFor(label, 5000))
            {
                qCritical() << "Re-enabling buildings must restore labels";
                return 78;
            }
            const auto moved =
                geometry->groundPosition(1.35059, 103.84910).value(QStringLiteral("position")).value<QVector3D>();
            controller.setBuildingLabels({QVariantMap{{QStringLiteral("latitude"), 1.35059},
                                                      {QStringLiteral("longitude"), 103.84910},
                                                      {QStringLiteral("text"), QStringLiteral("Moved label")}}});
            if (!QTest::qWaitFor(
                    [&] {
                        const auto labels = labelItem->labels();
                        return labels.size() == 1
                               && labels[0].toMap().value(QStringLiteral("labelText")).toString()
                                      == QStringLiteral("Moved label")
                               && labels[0].toMap().value(QStringLiteral("labelPosition")).value<QVector3D>() == moved;
                    },
                    5000))
            {
                qCritical() << "Republished labels must invalidate cached terrain positions";
                return 78;
            }
            QVariantList denseLabels;
            denseLabels.reserve(15001);
            denseLabels.append(QVariantMap{{QStringLiteral("latitude"), 1.35059},
                                           {QStringLiteral("longitude"), 103.84810},
                                           {QStringLiteral("text"), QStringLiteral("Building label")}});
            for (int x = 0; x < 150; ++x)
                for (int y = 0; y < 100; ++y)
                    denseLabels.append(QVariantMap{{QStringLiteral("latitude"), 1.20 + y * 0.003},
                                                   {QStringLiteral("longitude"), 103.62 + x * 0.003},
                                                   {QStringLiteral("text"), QStringLiteral("Nearby building")}});
            const int previousQueries = controller.buildingLabelQueries();
            controller.setBuildingLabels(denseLabels);
            if (!QTest::qWaitFor([&] { return controller.buildingLabelQueries() > previousQueries; }, 5000))
                return 78;
            const auto candidateCount =
                preview->property("buildingLabelCandidates").value<QJSValue>().toVariant().toList().size();
            if (candidateCount < 1 || candidateCount >= 1000)
            {
                qCritical() << "Spatial filtering must bound the label delegates:" << candidateCount;
                return 78;
            }
            QTest::qWait(200);
            const int stationaryQueries = controller.buildingLabelQueries();
            QTest::qWait(300);
            if (controller.buildingLabelQueries() != stationaryQueries)
            {
                qCritical() << "A stationary camera must not repeatedly rebuild building labels";
                return 78;
            }
            const auto oldBounds = preview->property("buildingLabelBounds").toRectF();
            const auto oldYaw = preview->property("cameraYaw");
            preview->setProperty("cameraYaw", oldYaw.toDouble() + 0.001);
            QTest::qWait(100);
            if (preview->property("buildingLabelBounds").toRectF() == oldBounds
                && controller.buildingLabelQueries() != stationaryQueries)
            {
                qCritical() << "Camera motion within the same tiles must retain the label candidates";
                return 78;
            }
            preview->setProperty("cameraYaw", oldYaw);
            const auto pitch = preview->property("cameraPitch");
            const auto perspective = preview->property("perspective");
            for (const auto& view : {std::pair{40.0, true}, std::pair{89.0, true}, std::pair{120.0, true},
                                     std::pair{200.0, true}, std::pair{300.0, true}, std::pair{40.0, false}})
            {
                preview->setProperty("cameraPitch", view.first);
                preview->setProperty("perspective", view.second);
                QTest::qWait(100);
                const QRectF bounds = preview->property("buildingLabelBounds").toRectF();
                int visibleSamples = 0;
                for (int x = -6; x <= 6; ++x)
                    for (int y = -6; y <= 6; ++y)
                    {
                        const double latitude = 1.35059 + y * 0.0015;
                        const double longitude = 103.84810 + x * 0.0015;
                        const auto ground = geometry->groundPosition(latitude, longitude);
                        if (!ground.value(QStringLiteral("visible")).toBool())
                            continue;
                        QVariant projected;
                        if (!QMetaObject::invokeMethod(preview, "projectPoint", Q_RETURN_ARG(QVariant, projected),
                                                       Q_ARG(QVariant, ground.value(QStringLiteral("position")))))
                            return 78;
                        const auto point = projected.value<QVector3D>();
                        if (point.x() >= 0 && point.x() < sceneView->property("width").toDouble() && point.y() >= 0
                            && point.y() < sceneView->property("height").toDouble() && point.z() >= 0
                            && point.z() <= preview->property("farPlane").toDouble()
                                                - preview->property("nearPlane").toDouble())
                        {
                            ++visibleSamples;
                            if (!bounds.contains(QPointF(longitude, latitude)))
                            {
                                qCritical() << "Building label bounds excluded a visible point" << view.first
                                            << view.second << bounds << longitude << latitude;
                                return 78;
                            }
                        }
                    }
                if (!visibleSamples)
                {
                    qCritical() << "Building label bounds test did not sample any visible terrain";
                    return 78;
                }
            }
            preview->setProperty("cameraPitch", pitch);
            preview->setProperty("perspective", perspective);
            QTest::qWait(100);
            const auto priorBounds = preview->property("buildingLabelBounds").toRectF();
            const int priorQueries = controller.buildingLabelQueries();
            const auto currentPan = preview->property("panOffset").value<QVector3D>();
            preview->setProperty("panOffset", QVariant::fromValue(currentPan + QVector3D(4000, 0, 0)));
            if (!QTest::qWaitFor(
                    [&] {
                        return preview->property("buildingLabelBounds").toRectF() != priorBounds
                               && controller.buildingLabelQueries() > priorQueries;
                    },
                    5000))
            {
                qCritical() << "Panning to another region must update building label candidates";
                return 78;
            }
            preview->setProperty("zoomScale", zoom);
            if (!QTest::qWaitFor([&] { return labelItem->labels().isEmpty(); }, 5000))
            {
                qCritical() << "Building labels must be hidden when zoomed out";
                return 78;
            }
            controller.setBuildingLabels({});
            mapState->setDisplayMask(mask);
            preview->setProperty("panOffset", pan);
        }
        if (iteration == 0 && (!mapState || !testTerrainAeroways(preview, *mapState, capture)))
            return 73;
        auto* flights = qobject_cast<TestFlightService*>(root->property("flights").value<QObject*>());
        if (iteration == 0
            && (!mapState || !flights || !testTerrainRailwaysAndFlights(preview, *mapState, *flights, capture)))
            return 74;
        auto* buses = qobject_cast<TestBusService*>(root->property("buses").value<QObject*>());
        if (iteration == 0 && (!mapState || !buses || !testTerrainBuses(preview, *mapState, *buses, capture)))
            return 75;
        if (iteration == 0 && !testTerrainFxaa(root, preview, capture))
            return 60;
#endif
        if (iteration == 0)
        {
            if (!outputImage.isEmpty() && !scene.save(outputImage))
            {
                qCritical() << "Cannot save terrain preview image" << outputImage;
                return 55;
            }
            if (!preview->setProperty("cameraYaw", 70))
                return 56;
            QTest::qWait(100);
            const QImage rotated = capture();
            int changedPixels = 0;
            for (int y = 0; y < scene.height(); ++y)
                for (int x = 0; x < scene.width(); ++x)
                    changedPixels += scene.pixel(x, y) != rotated.pixel(x, y);
            if (changedPixels < std::max(1, greenPixels / 10))
            {
                qCritical() << "The 3D camera must change the rendered geometry";
                return 56;
            }
            const QSize originalSize = window.size();
            window.resize(1000, 650);
            root->setSize(window.size());
            if (!QTest::qWaitFor(
                    [&] { return preview->size() == loader->size() && loader->width() == mapViewport->width(); }, 2000))
                return 57;
#ifdef HMIIOS_ENABLE_3D_TERRAIN
            QTest::qWait(100);
            if (!terrainFitsCamera(preview, *geometry))
            {
                qCritical() << "The terrain must remain inside the camera frustum after resizing";
                return 67;
            }
            window.resize(650, 1000);
            root->setSize(window.size());
            QTest::qWait(100);
            if (!terrainFitsCamera(preview, *geometry))
            {
                qCritical() << "Portrait aspect ratios must fit all terrain bounds";
                return 67;
            }
#endif
            window.resize(originalSize);
            root->setSize(originalSize);
            QTest::qWait(100);
            const QImage solid = capture();
            preview->setProperty("wireframe", true);
            QTest::qWait(100);
            const QImage wireframe = capture();
            if (wireframe.isNull())
            {
                qCritical() << "Cannot capture the wireframe terrain";
                return 62;
            }
            int wirePixels = 0;
            for (int y = 0; y < wireframe.height(); ++y)
                for (int x = 0; x < wireframe.width(); ++x)
                    wirePixels += wireframe.pixel(x, y) != solid.pixel(x, y);
            if (wireframe.size() != solid.size() || wirePixels < std::max(1, greenPixels / 10))
            {
                qCritical() << "Wireframe must visibly expose the indexed terrain grid" << wirePixels << greenPixels;
                return 62;
            }
            preview->setProperty("wireframe", false);
        }
#ifdef HMIIOS_ENABLE_3D_TERRAIN
        if (iteration == 0 && !testTerrainHud(window, root, preview, *geometry))
            return 78;
        if (iteration == 0 && !testTerrainNavigation(window, root, preview, *geometry, controller))
        {
            qCritical() << "3D controls, picking and fullscreen must preserve navigation and camera framing";
            return 68;
        }
        if (geometry->mesh() != snapshot || geometry->generationCount() != 1 || geometryChanges != 0
            || geometry->vertexData() != vertices || geometry->indexData() != indices)
        {
            qCritical() << "Camera, resize and wireframe changes must not regenerate or resubmit terrain buffers";
            return 63;
        }
        QObject::disconnect(connection);
        geometry->setSeed(42);
        if (!QTest::qWaitFor([&] { return !geometry->busy() && geometry->generationCount() == 2; }, 20000)
            || geometry->vertexData() != vertices || geometry->mesh() == snapshot)
        {
            qCritical()
                << "Changed terrain inputs must replace geometry while retaining the previous immutable snapshot";
            return 64;
        }
        geometry->setSeed(42);
        if (geometry->generationCount() != 2)
        {
            qCritical() << "Identical terrain inputs must not regenerate geometry";
            return 64;
        }
        if (iteration == 0)
        {
            geometry->setGridResolution(257);
            if (!QTest::qWaitFor([&] { return !geometry->busy() && geometry->generationCount() == 3; }, 20000)
                || geometry->vertexData().size() <= vertices.size() || capture().isNull()
                || geometry->indexData().size() != qsizetype(geometry->mesh()->indices().size() * 4))
            {
                qCritical() << "The larger grid must use complete 32-bit indexed buffers";
                return 65;
            }
            mapState->setDisplayLayer(256, false);
            if (!QTest::qWaitFor([&] { return !geometry->busy() && geometry->generationCount() == 4; }, 20000)
                || geometry->hasInlandWater() || !geometry->inlandWaterGeometry()->vertexData().isEmpty())
            {
                qCritical() << "Disabling inland water must clear its retained buffers";
                return 65;
            }
            mapState->setDisplayLayer(256, true);
            geometry->setSeed(43);
            geometry->setSeed(44);
            geometry->setSeed(45);
            if (!QTest::qWaitFor([&] { return !geometry->busy() && geometry->generationCount() == 5; }, 20000)
                || !geometry->hasInlandWater())
            {
                qCritical() << "Rapid input changes must coalesce into one latest-input result";
                return 65;
            }
            TerrainParameters expectedParameters;
            expectedParameters.columns = expectedParameters.rows = 257;
            expectedParameters.verticalExaggeration = 5;
            expectedParameters.maximumElevationMetres = 0;
            expectedParameters.seed = 45;
            const auto expected =
                CoastalTerrain(expectedParameters, controller.terrainContours().value<TerrainContours>(), true, true)
                    .generateMeshes();
            if (expected.land->vertices().size() != geometry->mesh()->vertices().size())
                return 65;
            for (size_t i = 0; i < expected.land->vertices().size(); ++i)
                if (expected.land->vertices()[i].position != geometry->mesh()->vertices()[i].position)
                {
                    qCritical() << "A stale worker result must never replace the newest terrain";
                    return 65;
                }
        }
        else
            geometry->setSeed(43);  // Unload while generation is still pending.
#endif
        if (!QMetaObject::invokeMethod(button, "click")
            || !QTest::qWaitFor([&] { return !loader->property("item").value<QObject*>() && mapViewport->isVisible(); },
                                2000)
            || fpsStatus->property("renderFps").toInt() != controller.fps() || capture() != baseline)
        {
            qCritical() << "Switching back must unload 3D and preserve the 2D viewport";
            return 58;
        }
        if (!inactiveMap || inactiveMap->navigationEvents != initialMapEvents || !mapState
            || mapState->displayMask() != initialMask)
        {
            qCritical() << "3D navigation must not deliver input to or change the hidden 2D map";
            return 68;
        }
        if (wireframeToggle->isVisible() || projectionToggle->isVisible() || resetButton->isVisible())
        {
            qCritical() << "Returning to 2D must hide all terrain sidebar controls";
            return 58;
        }
    }
#ifdef HMIIOS_ENABLE_3D_TERRAIN
    QQmlComponent invalidStartup(qmlEngine(root));
    invalidStartup.setData(R"(
        import QtQuick3D
        import HMIIOS.Terrain 1.0
        TerrainGeometry {
            contours: controller.terrainContours()
            gridResolution: 1
        }
    )",
                           QUrl());
    std::unique_ptr<QObject> startupObject(invalidStartup.create());
    auto* startupGeometry = qobject_cast<TerrainGeometry*>(startupObject.get());
    if (!startupGeometry || startupGeometry->busy() || startupGeometry->generationCount() != 0
        || startupGeometry->errorString().isEmpty())
    {
        qCritical() << "Invalid initial parameters must not launch an older valid generation";
        return 66;
    }
    int landPublications = 0;
    bool validLandPublication = true;
    std::optional<QVector3D> streamingCenter;
    QObject::connect(startupGeometry, &TerrainGeometry::landPatchesChanged, startupGeometry, [&] {
        if (!startupGeometry->landPatchCount())
            return;
        ++landPublications;
        validLandPublication &= startupGeometry->busy() && startupGeometry->generationCount() == 0
                                && !startupGeometry->mesh() && startupGeometry->terrainRadius() > 0;
        const auto center = startupGeometry->terrainCenter();
        if (streamingCenter)
            validLandPublication &= *streamingCenter == center;
        else
            streamingCenter = center;
        const auto model = startupGeometry->landPatches();
        const auto geometry =
            model->data(model->index(model->rowCount() - 1, 0), Qt::UserRole + 1).value<QQuick3DGeometry*>();
        validLandPublication &= geometry && !geometry->vertexData().isEmpty() && !geometry->indexData().isEmpty();
    });
    startupGeometry->setGridResolution(129);
    if (!QTest::qWaitFor([&] { return !startupGeometry->busy() && startupGeometry->generationCount() == 1; }, 20000)
        || !startupGeometry->errorString().isEmpty() || landPublications < 2 || !validLandPublication
        || startupGeometry->landPatchCount() != 0)
    {
        qCritical() << "Correcting rejected input back to the previous value must recover generation";
        return 66;
    }
    std::unique_ptr<QObject> interruptedObject(invalidStartup.create());
    auto* interruptedGeometry = qobject_cast<TerrainGeometry*>(interruptedObject.get());
    if (!interruptedGeometry)
        return 66;
    bool interrupted = false;
    QObject::connect(interruptedGeometry, &TerrainGeometry::landPatchesChanged, interruptedGeometry, [&] {
        if (!interrupted && interruptedGeometry->landPatchCount())
        {
            interrupted = true;
            interruptedGeometry->setGridResolution(1);
        }
    });
    interruptedGeometry->setGridResolution(129);
    if (!QTest::qWaitFor([&] { return interrupted && !interruptedGeometry->busy(); }, 20000)
        || interruptedGeometry->landPatchCount() != 0 || interruptedGeometry->generationCount() != 0
        || interruptedGeometry->errorString().isEmpty())
    {
        qCritical() << "Invalidating a streamed generation must discard patches and stale results";
        return 66;
    }
    controller.setStatusMessage(QString());
    if (!QMetaObject::invokeMethod(button, "click")
        || !QTest::qWaitFor([&] { return loader->property("status").toInt() == 1; }, 3000))
    {
        qCritical() << "Cannot load terrain for the invalid-input recovery test";
        return 66;
    }
    auto* invalidPreview = qobject_cast<QQuickItem*>(loader->property("item").value<QObject*>());
    auto* invalidGeometry =
        invalidPreview ? invalidPreview->findChild<TerrainGeometry*>(QStringLiteral("terrainGeometry")) : nullptr;
    if (!invalidGeometry)
    {
        qCritical() << "The recovery test requires the terrain geometry";
        return 66;
    }
    invalidGeometry->setSeed(100);
    invalidGeometry->setGridResolution(1);
    if (!QTest::qWaitFor([&] { return !root->property("terrain3DActive").toBool() && mapViewport->isVisible(); }, 2000)
        || controller.statusMessage().isEmpty())
    {
        qCritical() << "Invalid terrain inputs must notify the user and restore 2D";
        return 66;
    }
#endif
    controller.setStatusMessage(QString());
    if (!QMetaObject::invokeMethod(button, "click")
        || !QTest::qWaitFor([&] { return loader->property("status").toInt() == 1; }, 3000)
        || !loader->setProperty("source", QUrl(QStringLiteral("qrc:/qml3d/missing.qml")))
        || !QTest::qWaitFor([&] { return !root->property("terrain3DActive").toBool(); }, 2000)
        || !mapViewport->isVisible() || controller.statusMessage().isEmpty())
    {
        qCritical() << "A preview load failure must notify the user and restore 2D";
        return 59;
    }
    return 0;
}

#ifdef HMIIOS_ENABLE_3D_TERRAIN
static bool testTerrainBusRoutes(QQuickItem* preview, TerrainGeometry* terrain, TestController& controller,
                                 TestBusService& buses, MapViewModel& map)
{
    if (!preview)
        return false;
    constexpr std::uint64_t route1 = 1ULL << 30;
    constexpr std::uint64_t route2 = 1ULL << 32;
    constexpr std::uint64_t stop1 = 1ULL << 34;
    constexpr std::uint64_t stop2 = 1ULL << 36;
    constexpr std::uint64_t label1 = 1ULL << 35;
    constexpr std::uint64_t label2 = 1ULL << 37;
    const std::uint64_t water = map.displayMask() & (1ULL << 8);
    auto* first = preview->findChild<TerrainRoadGeometry*>(QStringLiteral("terrainRoadGeometry_busRoute1"));
    auto* second = preview->findChild<TerrainRoadGeometry*>(QStringLiteral("terrainRoadGeometry_busRoute2"));
    auto* firstModel = preview->findChild<QObject*>(QStringLiteral("terrainRoadModel_busRoute1"));
    auto* secondModel = preview->findChild<QObject*>(QStringLiteral("terrainRoadModel_busRoute2"));
    auto* firstMaterial = preview->findChild<QObject*>(QStringLiteral("terrainRoadMaterial_busRoute1"));
    auto* secondMaterial = preview->findChild<QObject*>(QStringLiteral("terrainRoadMaterial_busRoute2"));
    if (!first || !second || !firstModel || !secondModel || !firstMaterial || !secondMaterial
        || firstMaterial->property("baseColor").value<QColor>() != controller.terrainLayerColor(30)
        || secondMaterial->property("baseColor").value<QColor>() != controller.terrainLayerColor(32))
        return false;
    for (auto* material : {firstMaterial, secondMaterial})
    {
        const auto lighting = material->metaObject()->property(material->metaObject()->indexOfProperty("lighting"));
        if (material->property("lighting").toInt() != lighting.enumerator().keyToValue("FragmentLighting")
            || material->property("roughness").toFloat() > 0.25f
            || material->property("specularAmount").toFloat() < 0.8f
            || material->property("clearcoatAmount").toFloat() < 0.5f)
        {
            qCritical() << "Both terrain bus route directions must use glossy, lit materials";
            return false;
        }
    }

    BusRoute outbound, inbound;
    outbound.serviceNo = inbound.serviceNo = QStringLiteral("10");
    outbound.direction = 1;
    inbound.direction = 2;
    QVariantList qmlStops;
    for (int i = 0; i < 3; ++i)
    {
        RouteStop stop;
        stop.sequence = i + 1;
        stop.stop.busStopCode = QString::number(10001 + i);
        stop.stop.description = QStringLiteral("Stop %1").arg(i + 1);
        stop.stop.latitude = 1.35 + i * 0.001;
        stop.stop.longitude = 103.85 + i * 0.001;
        outbound.stops.append(stop);
        inbound.stops.prepend(stop);
        qmlStops.append(QVariantMap{
            {QStringLiteral("sequence"), stop.sequence},
            {QStringLiteral("busStopCode"), stop.stop.busStopCode},
            {QStringLiteral("description"), stop.stop.description},
            {QStringLiteral("latitude"), stop.stop.latitude},
            {QStringLiteral("longitude"), stop.stop.longitude},
        });
    }
    qmlStops.append(QVariantMap{{QStringLiteral("latitude"), 0}, {QStringLiteral("longitude"), 0}});
    QTemporaryDir roadDirectory;
    if (!roadDirectory.isValid())
        return false;
    const auto property = terrain->sceneMapProperty();
    const double detourLongitude = 103.8505;
    const double detourLatitude = 1.352;
    const double roadX[] = {103.85 * property.mapBuildScale, detourLongitude * property.mapBuildScale,
                            103.851 * property.mapBuildScale, 103.852 * property.mapBuildScale};
    const double roadY[] = {WGS84_TO_WGS84WEBMERCATOR(1.35) * property.mapBuildScale,
                            WGS84_TO_WGS84WEBMERCATOR(detourLatitude) * property.mapBuildScale,
                            WGS84_TO_WGS84WEBMERCATOR(1.351) * property.mapBuildScale,
                            WGS84_TO_WGS84WEBMERCATOR(1.352) * property.mapBuildScale};
    const QString roadPath = roadDirectory.filePath(QStringLiteral("route"));
    SHPHandle file = SHPCreate(roadPath.toLocal8Bit().constData(), SHPT_ARC);
    if (!file)
        return false;
    SHPObject* shape = SHPCreateSimpleObject(SHPT_ARC, 4, roadX, roadY, nullptr);
    const bool written = shape && SHPWriteObject(file, -1, shape) >= 0;
    if (shape)
        SHPDestroyObject(shape);
    SHPClose(file);
    auto graph = std::make_shared<RoadGraph>();
    const QString missing = roadDirectory.filePath(QStringLiteral("missing"));
    if (!written || !graph->build(roadPath, missing, missing))
    {
        qCritical() << "Unable to build the route test road network";
        return false;
    }
    map.setDisplayMask(water | (1ULL << 50));
    buses.setRoutes({
        QVariantMap{{QStringLiteral("serviceNo"), QStringLiteral("10")},
                    {QStringLiteral("direction"), 1},
                    {QStringLiteral("stops"), qmlStops}},
        QVariantMap{{QStringLiteral("serviceNo"), QStringLiteral("10")},
                    {QStringLiteral("direction"), 2},
                    {QStringLiteral("stops"), qmlStops}},
    });
    controller.setBusRoutes({outbound, inbound}, graph);
    if (first->enabled() || second->enabled()
        || preview->findChild<QObject*>(QStringLiteral("terrainBusStop_10_1_10001_1")))
    {
        qCritical() << "Unrelated mask bits must not enable bus routes or stops";
        return false;
    }

    map.setDisplayMask(water | route1 | route2 | stop1 | stop2);
    if (!QTest::qWaitFor(
            [&] {
                return !first->busy() && !second->busy() && first->generationCount() > 0
                       && second->generationCount() > 0 && !first->vertexData().isEmpty()
                       && !second->vertexData().isEmpty();
            },
            30000))
    {
        qCritical() << "Both bus route directions must produce terrain geometry" << first->errorString()
                    << second->errorString();
        return false;
    }
    float position[3];
    std::memcpy(position, first->vertexData().constData(), sizeof(position));
    float secondPosition[3];
    std::memcpy(secondPosition, second->vertexData().constData(), sizeof(secondPosition));
    for (const auto* geometry : {first, second})
    {
        float vertices[12];
        std::memcpy(vertices, geometry->vertexData().constData(), sizeof(vertices));
        const float width = std::hypot(vertices[0] - vertices[6], vertices[2] - vertices[8]);
        if (std::abs(width - 32.0f) > 0.01f)
        {
            qCritical() << "Terrain bus route ribbons must be half their previous 64-unit width" << width;
            return false;
        }
    }
    if (std::abs(position[1] - 4.0f) > 0.001f || std::abs(secondPosition[1] - 5.0f) > 0.001f
        || !firstModel->property("visible").toBool() || !secondModel->property("visible").toBool())
    {
        qCritical() << "Bus routes must be draped above the road surface";
        return false;
    }
    const double expectedX = X_WGS84_BUILD_COORD_TO_MAP_COORD(detourLongitude, property);
    const double expectedZ = -Y_WGS84_BUILD_COORD_TO_MAP_COORD(detourLatitude, property);
    double nearestDetour = std::numeric_limits<double>::max();
    const QByteArray routeVertices = first->vertexData();
    for (qsizetype offset = 0; offset < routeVertices.size(); offset += 6 * sizeof(float))
    {
        float point[3];
        std::memcpy(point, routeVertices.constData() + offset, sizeof(point));
        nearestDetour = std::min(nearestDetour, std::hypot(point[0] - expectedX, point[2] - expectedZ));
    }
    if (nearestDetour > 40.0)
    {
        qCritical() << "Bus route must follow the road-network detour rather than connect stops directly"
                    << nearestDetour;
        return false;
    }
    const int firstRouteGeneration = first->generationCount();
    const int secondRouteGeneration = second->generationCount();
    const auto routeSources = first->sources().value<TerrainRoadSources>();
    auto otherAeroways = routeSources;
    otherAeroways.airWays = std::make_shared<const LayerGeometry>();
    first->setSources(QVariant::fromValue(otherAeroways));
    second->setSources(QVariant::fromValue(otherAeroways));
    if (first->busy() || second->busy() || first->generationCount() != firstRouteGeneration
        || second->generationCount() != secondRouteGeneration)
    {
        qCritical() << "Aeroway updates must not regenerate bus routes";
        return false;
    }
    first->setSources(QVariant::fromValue(routeSources));
    second->setSources(QVariant::fromValue(routeSources));
    auto* firstStop = preview->findChild<QObject*>(QStringLiteral("terrainBusStop_10_1_10001_1"));
    auto* secondStop = preview->findChild<QObject*>(QStringLiteral("terrainBusStop_10_2_10001_1"));
    if (!firstStop || !secondStop || !firstStop->property("visible").toBool()
        || !secondStop->property("visible").toBool()
        || preview->findChildren<QObject*>(QRegularExpression(QStringLiteral("^terrainBusStop_"))).size() != 6
        || terrainLabel(preview, QStringLiteral("terrainBusStopLabel_10_1_10001_1")))
    {
        qCritical() << "Enabled directions must show valid stops without labels";
        return false;
    }
    map.setDisplayMask(water | route1 | route2 | stop1 | stop2 | label1 | label2);
    if (!QTest::qWaitFor(
            [&] {
                return terrainLabel(preview, QStringLiteral("terrainBusStopLabel_10_1_10001_1"))
                       && terrainLabel(preview, QStringLiteral("terrainBusStopLabel_10_2_10001_1"));
            },
            3000))
    {
        qCritical() << "Checked bus route filters must create stop labels";
        return false;
    }
    auto* firstLabel = terrainLabel(preview, QStringLiteral("terrainBusStopLabel_10_1_10001_1"));
    auto* secondLabel = terrainLabel(preview, QStringLiteral("terrainBusStopLabel_10_2_10001_1"));
    if (!firstLabel || !secondLabel || firstLabel->property("text").toString() != QStringLiteral("D1: Stop 1 (10001)"))
    {
        qCritical() << "Checked bus route filters must show stop labels";
        return false;
    }
    const bool originalPerspective = preview->property("perspective").toBool();
    const double originalZoom = preview->property("zoomScale").toDouble();
    const QSizeF originalSize = preview->size();
    preview->setSize(QSizeF(1000, 750));
    for (const bool perspective : {true, false})
    {
        preview->setProperty("perspective", perspective);
        preview->setProperty("zoomScale", 1.0);
        const double baseScale = preview->property("mapScale").toDouble();
        for (const double scale : {0.49, 0.51})
        {
            preview->setProperty("zoomScale", baseScale / scale);
            if (std::abs(preview->property("mapScale").toDouble() - scale) > 0.000001
                || firstLabel->property("markerVisible").toBool() != (scale > 0.5)
                || secondLabel->property("markerVisible").toBool() != (scale > 0.5)
                || !firstStop->property("visible").toBool() || !secondStop->property("visible").toBool())
            {
                qCritical() << "Both bus route directions must show labels only above the 2D zoom threshold"
                            << perspective << scale;
                return false;
            }
        }
    }
    preview->setProperty("perspective", originalPerspective);
    preview->setProperty("zoomScale",
                         preview->property("mapScale").toDouble() * preview->property("zoomScale").toDouble() / 0.51);
    const int firstGeneration = first->generationCount();
    map.setDisplayMask(water | route1 | stop1 | label1);
    if (!first->enabled() || second->enabled() || secondModel->property("visible").toBool()
        || secondStop->property("visible").toBool() || secondLabel->property("markerVisible").toBool()
        || first->generationCount() != firstGeneration)
    {
        qCritical() << "Direction filters must operate independently";
        return false;
    }

    outbound.stops[0].stop.longitude += 0.003;
    QVariantMap movedStop = qmlStops[0].toMap();
    movedStop[QStringLiteral("longitude")] = outbound.stops[0].stop.longitude;
    qmlStops[0] = movedStop;
    buses.setRoutes({QVariantMap{{QStringLiteral("serviceNo"), QStringLiteral("10")},
                                 {QStringLiteral("direction"), 1},
                                 {QStringLiteral("stops"), qmlStops}}});
    controller.setBusRoutes({outbound}, graph);
    if (!QTest::qWaitFor(
            [&] {
                return !first->busy() && first->generationCount() > firstGeneration
                       && first->vertexData() != routeVertices;
            },
            30000))
    {
        qCritical() << "Changing a bus route must replace its terrain geometry";
        return false;
    }
    const int updatedGeneration = first->generationCount();
    controller.setBusRoutes({inbound, outbound}, graph);
    controller.setBusRoutes({}, graph);
    buses.setRoutes({});
    if (!QTest::qWaitFor(
            [&] {
                return !first->busy() && first->generationCount() > updatedGeneration && first->vertexData().isEmpty();
            },
            30000)
        || preview->findChild<QObject*>(QStringLiteral("terrainBusStop_10_1_10001_1"))
        || terrain->generationCount() != 1)
    {
        qCritical() << "Clearing routes must remove lines and stops without rebuilding terrain";
        return false;
    }
    preview->setProperty("zoomScale", originalZoom);
    preview->setSize(originalSize);
    return true;
}

static bool testBuildingRestart(const MapProperty& initial)
{
    TerrainGeometry owner;
    TerrainBuildings buildings(&owner);
    auto intermediate = initial;
    intermediate.centerX += 0.01f;
    auto latest = initial;
    latest.centerX += 0.02f;
    bool restarted = false;
    QString error;
    QObject::connect(&buildings, &TerrainBuildings::error, &buildings,
                     [&](const QString& message) { error = message; });
    QObject::connect(&buildings, &TerrainBuildings::loadingChanged, &buildings, [&] {
        if (buildings.isLoading() && !restarted)
        {
            restarted = true;
            buildings.load(intermediate);
            buildings.load(latest);
        }
    });
    buildings.load(initial);
    auto* model = buildings.model();
    if (!QTest::qWaitFor([&] { return restarted && !buildings.isLoading() && model->rowCount() == 3; }, 30000)
        || !error.isEmpty())
    {
        qCritical() << "Building loading must restart with the latest map transform" << error;
        return false;
    }
    const auto* geometry = model->index(0, 0).data(Qt::UserRole + 1).value<QQuick3DGeometry*>();
    if (!geometry || geometry->vertexData().size() < qsizetype(sizeof(float)))
        return false;
    float x = 0;
    std::memcpy(&x, geometry->vertexData().constData(), sizeof(x));
    const double expected = X_WGS84_BUILD_COORD_TO_MAP_COORD(103.833, latest);
    if (std::abs(x - expected) > 0.1)
    {
        qCritical() << "A cancelled building load must not publish the old map transform" << x << expected;
        return false;
    }
    buildings.load(latest);
    if (buildings.isLoading() || model->rowCount() != 3)
    {
        qCritical() << "An unchanged building transform must not restart loading";
        return false;
    }
    return true;
}

// A 111 m block with a courtyard, a hidden outline, and enough raised parts to need three batches.
static QByteArray buildingFixture(bool invalidData)
{
    const auto ring = [](double longitude, double latitude, double size) {
        const auto point = [&](int east, int north) {
            return QByteArray("[") + QByteArray::number(longitude + east * size, 'f', 6) + ','
                   + QByteArray::number(latitude + north * size, 'f', 6) + ']';
        };
        return "[" + point(0, 0) + ',' + point(1, 0) + ',' + point(1, 1) + ',' + point(0, 1) + ',' + point(0, 0) + "]";
    };
    const auto feature = [](const QByteArray& properties, const QByteArray& type, const QByteArray& coordinates) {
        return R"({"type":"Feature","properties":{)" + properties + R"(},"geometry":{"type":")" + type
               + R"(","coordinates":)" + coordinates + "}}";
    };
    QByteArrayList parts;
    for (int i = 0; i < 14000; ++i)
        parts += "[" + ring(103.835 + (i % 140) * 0.00004, 1.366 + (i / 140) * 0.00004, 0.00002) + "]";
    QByteArrayList features{
        feature(R"("render_height":20)", "Polygon",
                "[" + ring(103.833, 1.366, 0.001) + ',' + ring(103.8334, 1.3664, 0.0002) + "]"),
        feature(R"("render_height":99,"hide_3d":true)", "Polygon", "[" + ring(103.833, 1.366, 0.001) + "]"),
        feature(R"("render_height":10,"render_min_height":5)", "MultiPolygon", "[" + parts.join(',') + "]")};
    if (invalidData)
        features += feature(R"("render_height":10)", "Polygon", R"([[["east","north"]]])");
    return R"({"type":"FeatureCollection","features":[)" + features.join(",\n") + "]}";
}

static bool testBuildingLabelIndex()
{
    const QRectF bounds(103.8, 1.3, 0.01, 0.01);
    auto geometry = std::make_shared<LayerGeometry>();
    geometry->labels = {{bounds.right(), bounds.bottom(), 0, false, "upper"},
                        {bounds.left(), bounds.top(), 0, false, "lower"},
                        {bounds.right() + 0.01, bounds.top(), 0, false, "outside"},
                        {bounds.left(), bounds.top() - 0.01, 0, false, "outside"},
                        {bounds.left(), bounds.top(), 0, false, ""}};
    TerrainBuildingLabels index;
    index.reset(geometry);
    const auto found = index.inBounds(bounds);
    if (found.size() != 2 || found[0].toMap().value(QStringLiteral("text")).toString() != QStringLiteral("lower")
        || found[1].toMap().value(QStringLiteral("text")).toString() != QStringLiteral("upper")
        || !index.inBounds(QRectF()).isEmpty())
    {
        qCritical() << "Building label index must include boundary points and exclude other labels";
        return false;
    }
    index.reset(std::make_shared<LayerGeometry>());
    if (!index.inBounds(bounds).isEmpty())
    {
        qCritical() << "Replacing building geometry must clear the old label index";
        return false;
    }
    return true;
}

static int testBuildingStreaming(bool realData, bool invalidData, bool closeEarly = false, bool busRouteTest = false)
{
    if (!testBuildingLabelIndex())
        return 1;
    QTemporaryDir temporary;
    if (!temporary.isValid())
        return 1;
    const QString previousDirectory = QDir::currentPath();
    struct RestoreDirectory
    {
        QString path;
        ~RestoreDirectory() { QDir::setCurrent(path); }
    } restore{previousDirectory};
    if (!realData)
    {
        if (!QDir().mkpath(temporary.path() + QStringLiteral("/buildings3d")) || !QDir::setCurrent(temporary.path()))
            return 1;
        QFile file(QStringLiteral("buildings3d/buildings.geojson"));
        if (!file.open(QIODevice::WriteOnly))
            return 1;
        const QByteArray fixture = buildingFixture(invalidData);
        if (file.write(fixture) != fixture.size())
            return 1;
        file.close();
    }

    qmlRegisterType<TerrainGeometry>("HMIIOS.Terrain", 1, 0, "TerrainGeometry");
    qmlRegisterType<TerrainBuildingLabelItem>("HMIIOS.Terrain", 1, 0, "TerrainBuildingLabelItem");
    qmlRegisterType<OceanFftTexture>("HMIIOS.Terrain", 1, 0, "OceanFftTexture");
    qmlRegisterType<AircraftGeometry>("HMIIOS.Terrain", 1, 0, "AircraftGeometry");
    qmlRegisterType<TerrainRoadGeometry>("HMIIOS.Terrain", 1, 0, "TerrainRoadGeometry");
    qmlRegisterType<TerrainLandUseGeometry>("HMIIOS.Terrain", 1, 0, "TerrainLandUseGeometry");
    qmlRegisterType<TerrainFlightTrailGeometry>("HMIIOS.Terrain", 1, 0, "TerrainFlightTrailGeometry");
    QQmlEngine engine;
    TestController controller;
    TestConfigService config;
    TestBusService buses;
    TestFlightService flights;
    MapViewModel map;
    map.setDisplayLayer(1ULL << 10, true);
    map.setDisplayLayer(1ULL << 11, true);
    engine.rootContext()->setContextProperty(QStringLiteral("controller"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("appConfig"), &config);
    engine.rootContext()->setContextProperty(QStringLiteral("busInfo"), &buses);
    engine.rootContext()->setContextProperty(QStringLiteral("flightTracking"), &flights);
    engine.rootContext()->setContextProperty(QStringLiteral("mapViewModel"), &map);
    QStringList warnings;
    QObject::connect(&engine, &QQmlEngine::warnings, &engine, [&](const QList<QQmlError>& errors) {
        for (const auto& error : errors)
            warnings.append(error.toString());
    });
    QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/qml3d/TerrainPreview.qml")));
    std::unique_ptr<QObject> object(component.create());
    auto* terrain = object ? object->findChild<TerrainGeometry*>(QStringLiteral("terrainGeometry")) : nullptr;
    if (!terrain)
    {
        qCritical() << component.errors();
        return 1;
    }
    auto* environment = object->findChild<QObject*>(QStringLiteral("terrainSceneEnvironment"));
    if (!environment)
        return 1;
    const int modeProperty = environment->metaObject()->indexOfProperty("antialiasingMode");
    const int qualityProperty = environment->metaObject()->indexOfProperty("antialiasingQuality");
    if (modeProperty < 0 || qualityProperty < 0)
        return 1;
    const QMetaEnum modes = environment->metaObject()->property(modeProperty).enumerator();
    const QMetaEnum qualities = environment->metaObject()->property(qualityProperty).enumerator();
    auto* fxaa = object->findChild<QObject*>(QStringLiteral("terrainFxaa"));
    QQmlListReference effects(environment, "effects");
    if (!fxaa || !effects.isValid())
        return 1;
    for (const auto& option : {std::pair{0, "High"}, std::pair{1, "High"}, std::pair{2, "Medium"}, std::pair{4, "High"},
                               std::pair{8, "VeryHigh"}})
    {
        if (!config.setValue(QStringLiteral("display"), QStringLiteral("terrainAntialiasing"),
                             QString::number(option.first))
            || environment->property("antialiasingMode").toInt() != modes.keyToValue(option.first < 2 ? "NoAA" : "MSAA")
            || environment->property("antialiasingQuality").toInt() != qualities.keyToValue(option.second)
            || effects.count() != (option.first == 1 ? 1 : 0) || (option.first == 1 && effects.at(0) != fxaa))
        {
            qCritical() << "3D antialiasing option did not update the scene:" << option.first;
            return 1;
        }
    }
    auto* model = terrain->buildingMeshes();
    int publications = 0;
    bool publishedWhileLoading = true;
    bool closed = false;
    QString error;
    QObject::connect(model, &QAbstractItemModel::rowsInserted, &engine, [&](const QModelIndex&, int first, int last) {
        publications += last - first + 1;
        publishedWhileLoading &= terrain->buildingsLoading() && !terrain->busy() && terrain->generationCount() > 0
                                 && !object->findChildren<QObject*>(QStringLiteral("terrainBuildingsModel")).isEmpty();
        if (closeEarly && publications == 1)
            QTimer::singleShot(0, &engine, [&] {
                object.reset();
                closed = true;
            });
    });
    QObject::connect(terrain, &TerrainGeometry::buildingsError, &engine,
                     [&](const QString& message) { error = message; });
    if (closeEarly)
    {
        if (!QTest::qWaitFor([&] { return closed; }, 30000) || !QThreadPool::globalInstance()->waitForDone(10000))
        {
            qCritical() << "Closing the preview must stop the building loader";
            return 1;
        }
        QCoreApplication::processEvents();
        return 0;
    }
    if (!QTest::qWaitFor([&] { return terrain->generationCount() > 0 && !terrain->buildingsLoading(); },
                         realData ? 120000 : 30000))
    {
        qCritical() << "Building loading did not complete";
        return 1;
    }
    if (!publishedWhileLoading || publications < 2 || model->rowCount() != publications
        || invalidData == error.isEmpty() || !warnings.isEmpty())
    {
        qCritical() << "Building batches or errors were not published progressively" << publications
                    << publishedWhileLoading << error << warnings;
        return 1;
    }
    const auto renderedModels = object->findChildren<QObject*>(QStringLiteral("terrainBuildingsModel"));
    if (renderedModels.size() != publications)
    {
        qCritical() << "Every streamed building batch must create a visible model";
        return 1;
    }
    for (auto* renderedModel : renderedModels)
        if (!renderedModel->property("geometry").value<QObject*>() || !renderedModel->property("visible").toBool())
        {
            qCritical() << "A streamed building model is not visible or has no geometry";
            return 1;
        }
    if (!realData && !invalidData)
    {
        const auto initialMask = map.displayMask();
        const auto first = model->index(0, 0).data(Qt::UserRole + 1).value<QQuick3DGeometry*>();
        map.setDisplayLayer(1ULL << 11, false);
        for (auto* renderedModel : renderedModels)
            if (!renderedModel->property("visible").toBool())
            {
                qCritical() << "The partial buildings filter must retain building models";
                return 1;
            }
        map.setDisplayLayer(1ULL << 10, false);
        for (auto* renderedModel : renderedModels)
            if (renderedModel->property("visible").toBool())
            {
                qCritical() << "Disabling buildings must hide every building model";
                return 1;
            }
        if (terrain->buildingsLoading() || model->rowCount() != publications
            || model->index(0, 0).data(Qt::UserRole + 1).value<QQuick3DGeometry*>() != first)
        {
            qCritical() << "Changing the buildings filter must not reload building geometry";
            return 1;
        }
        map.setDisplayMask(initialMask);
        for (auto* renderedModel : renderedModels)
            if (!renderedModel->property("visible").toBool())
            {
                qCritical() << "Re-enabling buildings must restore building models";
                return 1;
            }
    }
    const auto materials = object->findChildren<QObject*>(QStringLiteral("terrainBuildingMaterial"));
    if (materials.size() != publications)
        return 1;
    for (auto* material : materials)
    {
        const int property = material->metaObject()->indexOfProperty("sourceBlend");
        if (property < 0
            || material->property("fragmentShader").toUrl()
                   != QUrl(QStringLiteral("qrc:/hmiios2014/shaders/building.frag"))
            || material->property("sourceBlend").toInt()
                   != material->metaObject()->property(property).enumerator().keyToValue("NoBlend")
            || material->property("destinationBlend").toInt()
                   != material->metaObject()->property(property).enumerator().keyToValue("NoBlend"))
        {
            qCritical() << "Buildings must use the opaque stylized shader";
            return 1;
        }
    }
    qsizetype triangles = 0;
    for (int i = 0; i < model->rowCount(); ++i)
    {
        auto* geometry = model->index(i, 0).data(Qt::UserRole + 1).value<QQuick3DGeometry*>();
        if (!geometry || geometry->vertexData().isEmpty() || geometry->indexData().isEmpty())
            return 1;
        triangles += geometry->indexData().size() / (3 * sizeof(std::uint32_t));
        if (!realData)
        {
            const QByteArray data = geometry->vertexData();
            for (qsizetype vertex = 0; vertex < data.size() / (8 * sizeof(float)); ++vertex)
            {
                float values[8];
                std::memcpy(values, data.constData() + vertex * sizeof(values), sizeof(values));
                const bool roof = values[4] == 1;
                const auto corner = [](float uv) { return uv == 0 || uv == 1; };
                if (roof ? values[6] != 0.5f || values[7] != 0.5f : !corner(values[6]) || !corner(values[7]))
                {
                    qCritical() << "Only building walls may carry outlined facade coordinates";
                    return 1;
                }
            }
        }
    }
    // Two full batches of 65536+ triangles are published before the invalid last feature is reached.
    if (!realData && triangles != (invalidData ? 131084 : 140024))
    {
        qCritical() << "Building triangle count differs from the fixture:" << triangles;
        return 1;
    }
    if (!realData && !invalidData)
    {
        const auto property = terrain->sceneMapProperty();
        const auto above = [&](double longitude, double latitude) {
            return QVector3D(X_WGS84_BUILD_COORD_TO_MAP_COORD(longitude, property), 100,
                             -Y_WGS84_BUILD_COORD_TO_MAP_COORD(latitude, property));
        };
        const auto origin = above(103.8332, 1.3662);
        const auto hit = terrain->pickRay(origin, {0, -1, 0}, 200);
        const auto hiddenHit = terrain->pickRay(origin, {0, -1, 0}, 200, false);
        const auto courtyardHit = terrain->pickRay(above(103.8335, 1.3665), {0, -1, 0}, 200);
        if (hit.value(QStringLiteral("surface")) != QStringLiteral("building")
            || hiddenHit.value(QStringLiteral("surface")) == QStringLiteral("building")
            || courtyardHit.value(QStringLiteral("surface")) == QStringLiteral("building")
            || std::abs(hit.value(QStringLiteral("elevationMetres")).toDouble() - 23) > 0.01
            || std::abs(terrain->terrainCenter().y() - 11.5) > 0.01)
        {
            qCritical() << "Buildings must contribute to picking and scene bounds" << hit << courtyardHit;
            return 1;
        }
        if (!testBuildingRestart(property))
            return 1;
    }
    if (realData && triangles < 4000000)
    {
        qCritical() << "The building dataset was not completely loaded:" << triangles;
        return 1;
    }
    if (busRouteTest)
    {
        if (!testTerrainBusRoutes(qobject_cast<QQuickItem*>(object.get()), terrain, controller, buses, map))
            return 1;
        if (!warnings.isEmpty())
        {
            qCritical() << "Terrain bus routes must not emit QML warnings" << warnings;
            return 1;
        }
    }
    if (!realData && !invalidData)
    {
        const auto first = model->index(0, 0).data(Qt::UserRole + 1).value<QQuick3DGeometry*>();
        const int generation = terrain->generationCount();
        terrain->setInlandWaterEnabled(false);
        if (!QTest::qWaitFor([&] { return !terrain->busy() && terrain->generationCount() > generation; }, 30000)
            || terrain->buildingsLoading() || model->rowCount() != publications
            || model->index(0, 0).data(Qt::UserRole + 1).value<QQuick3DGeometry*>() != first)
        {
            qCritical() << "Changing water visibility must not reload the buildings";
            return 1;
        }
        float originalX = 0;
        std::memcpy(&originalX, first->vertexData().constData(), sizeof(originalX));
        auto contours = controller.terrainContours().value<TerrainContours>();
        auto changedCoast = std::make_shared<LayerGeometry>(*contours.coast);
        changedCoast->property.centerX += 0.01f;
        contours.coast = changedCoast;
        const int beforeChange = terrain->generationCount();
        terrain->setContours(QVariant::fromValue(contours));
        if (!QTest::qWaitFor(
                [&] {
                    return !terrain->busy() && terrain->generationCount() > beforeChange && !terrain->buildingsLoading()
                           && model->rowCount() == 3 && publications >= 6;
                },
                30000))
        {
            qCritical() << "Changing the map transform must reload building batches";
            return 1;
        }
        auto* transformed = model->index(0, 0).data(Qt::UserRole + 1).value<QQuick3DGeometry*>();
        float transformedX = 0;
        if (!transformed)
            return 1;
        std::memcpy(&transformedX, transformed->vertexData().constData(), sizeof(transformedX));
        if (std::abs((transformedX - originalX)
                     + (changedCoast->property.centerX
                        - controller.terrainContours().value<TerrainContours>().coast->property.centerX)
                           * changedCoast->property.mapBuildScale)
            > 0.1)
        {
            qCritical() << "Reloaded building batches must use the new map transform";
            return 1;
        }
    }
    qInfo() << "Building batches:" << publications << "triangles:" << triangles;
    return 0;
}
#endif

#ifdef HMIIOS_ENABLE_3D_TERRAIN
static bool testTerrainCameraPersistence(QQmlEngine& engine, TestConfigService& config)
{
    QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/qml3d/TerrainPreview.qml")));
    std::unique_ptr<QObject> first(component.create());
    if (!first)
    {
        qCritical() << "Cannot create terrain camera persistence test:" << component.errors();
        return false;
    }
    const QVector3D pan(1250.25f, 12.5f, -840.75f);
    first->setProperty("cameraYaw", 123.5);
    first->setProperty("cameraPitch", 27.25);
    first->setProperty("cameraRoll", -15.5);
    first->setProperty("zoomScale", 0.0000125);
    first->setProperty("panOffset", QVariant::fromValue(pan));
    first.reset();
    std::unique_ptr<QObject> restored(component.create());
    auto* rig = restored ? restored->findChild<QObject*>(QStringLiteral("terrainCameraRig")) : nullptr;
    if (!restored || !rig || restored->property("cameraYaw").toDouble() != 123.5
        || restored->property("cameraPitch").toDouble() != 27.25 || restored->property("cameraRoll").toDouble() != -15.5
        || restored->property("zoomScale").toDouble() != 0.0000125
        || restored->property("panOffset").value<QVector3D>() != pan
        || rig->property("eulerRotation").value<QVector3D>() != QVector3D(-27.25f, 123.5f, -15.5f))
    {
        qCritical() << "Reopened terrain must restore pan, yaw, pitch, roll and zoom from configuration";
        return false;
    }
    config.setValue(QStringLiteral("terrainCamera"), QStringLiteral("yaw"), QStringLiteral("210"));
    config.setValue(QStringLiteral("terrainCamera"), QStringLiteral("pitch"), QStringLiteral("65"));
    config.setValue(QStringLiteral("terrainCamera"), QStringLiteral("roll"), QStringLiteral("12"));
    if (rig->property("eulerRotation").value<QVector3D>() != QVector3D(-65, 210, 12))
    {
        qCritical() << "An open terrain must apply camera settings edited in the configuration";
        return false;
    }
    auto* sun = restored->findChild<QObject*>(QStringLiteral("terrainSunLight"));
    config.setValue(QStringLiteral("terrainSun"), QStringLiteral("azimuth"), QStringLiteral("90"));
    config.setValue(QStringLiteral("terrainSun"), QStringLiteral("elevation"), QStringLiteral("45"));
    const bool sunMoved = sun && sun->property("eulerRotation").value<QVector3D>() == QVector3D(-45, 90, 0);
    config.setValue(QStringLiteral("terrainSun"), QStringLiteral("azimuth"), QStringLiteral("210"));
    config.setValue(QStringLiteral("terrainSun"), QStringLiteral("elevation"), QStringLiteral("30"));
    if (!sunMoved)
    {
        qCritical() << "An open terrain must move the sun when its configuration changes";
        return false;
    }
    if (!QMetaObject::invokeMethod(restored.get(), "resetCamera")
        || config.values().value(QStringLiteral("terrainCamera.yaw")).toDouble() != 35
        || config.values().value(QStringLiteral("terrainCamera.pitch")).toDouble() != 40
        || config.values().value(QStringLiteral("terrainCamera.roll")).toDouble() != 0
        || config.values().value(QStringLiteral("terrainCamera.zoomScale")).toDouble() != 1
        || config.values().value(QStringLiteral("terrainCamera.panX")).toDouble() != 0
        || config.values().value(QStringLiteral("terrainCamera.panY")).toDouble() != 0
        || config.values().value(QStringLiteral("terrainCamera.panZ")).toDouble() != 0)
    {
        qCritical() << "Reset must replace the persisted terrain camera settings";
        return false;
    }
    return true;
}

static int testOceanFft()
{
    qmlRegisterType<OceanFftTexture>("HMIIOS.Terrain", 1, 0, "OceanFftTexture");
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData("import HMIIOS.Terrain 1.0\nOceanFftTexture { wavesEnabled: false }", QUrl());
    std::unique_ptr<QObject> object(component.create());
    auto* texture = qobject_cast<OceanFftTexture*>(object.get());
    if (!texture)
    {
        qCritical() << "Cannot instantiate ocean FFT texture:" << component.errors();
        return 1;
    }
    QTest::qWait(200);
    if (texture->ready() || !texture->errorString().isEmpty() || !isFlatOceanTexture(texture->textureData()))
    {
        qCritical() << "Initially disabled waves must remain flat without starting FFT";
        return 1;
    }
    const QByteArray zeroDisplacement(256 * 256 * 4 * int(sizeof(float)), '\0');
    if (texture->displacementTexture()->textureData() != zeroDisplacement)
    {
        qCritical() << "Disabled waves must have zero horizontal displacement";
        return 1;
    }
    texture->setWavesEnabled(true);
    if (!QTest::qWaitFor([&] { return texture->ready() || !texture->errorString().isEmpty(); }, 15000))
    {
        qCritical() << "Ocean FFT did not produce a frame";
        return 1;
    }
    if (!texture->errorString().isEmpty())
    {
        qCritical() << texture->errorString();
        return texture->errorString().contains(QStringLiteral("OpenGL 4.3")) ? 77 : 1;
    }
    const QByteArray first = texture->textureData();
    const QByteArray firstDisplacement = texture->displacementTexture()->textureData();
    QTest::qWait(500);
    const QByteArray second = texture->textureData();
    const QByteArray secondDisplacement = texture->displacementTexture()->textureData();
    if (firstDisplacement == secondDisplacement || secondDisplacement.size() != zeroDisplacement.size())
    {
        qCritical() << "FFT must generate changing horizontal displacement";
        return 1;
    }
    double maximumX = 0, maximumZ = 0;
    for (int i = 0; i < 256 * 256; ++i)
    {
        std::array<float, 4> values;
        std::memcpy(values.data(), secondDisplacement.constData() + i * 4 * sizeof(float), sizeof(values));
        for (float value : values)
            if (!std::isfinite(value))
            {
                qCritical() << "FFT horizontal displacement must be finite";
                return 1;
            }
        maximumX = std::max(maximumX, std::abs(double(values[0])));
        maximumZ = std::max(maximumZ, std::abs(double(values[2])));
    }
    if (maximumX < 0.00001 || maximumZ < 0.00001)
    {
        qCritical() << "FFT must displace both horizontal axes";
        return 1;
    }
    if (first == second || first.size() != 256 * 256 * 4 * int(sizeof(float)))
    {
        qCritical() << "Ocean FFT must produce changing floating-point wave data";
        return 1;
    }
    double minHeight = 0, maxHeight = 0;
    for (int i = 0; i < 256 * 256; ++i)
    {
        std::array<float, 4> values;
        std::memcpy(values.data(), second.constData() + i * 4 * sizeof(float), 4 * sizeof(float));
        for (int j = 0; j < 4; ++j)
            if (!std::isfinite(values[j]))
            {
                qCritical() << "Ocean FFT produced non-finite output";
                return 1;
            }
        minHeight = std::min(minHeight, double(values[3]));
        maxHeight = std::max(maxHeight, double(values[3]));
    }
    qInfo() << "Ocean FFT height range:" << minHeight << maxHeight;
    if (maxHeight - minHeight < 0.00001)
    {
        qCritical() << "Ocean FFT must generate non-flat waves";
        return 1;
    }
    texture->setWavesEnabled(false);
    QTest::qWait(250);
    if (texture->ready() || !isFlatOceanTexture(texture->textureData())
        || texture->displacementTexture()->textureData() != zeroDisplacement)
    {
        qCritical() << "Disabled waves must stay flat";
        return 1;
    }
    texture->setWavesEnabled(true);
    if (!QTest::qWaitFor([&] { return texture->ready() || !texture->errorString().isEmpty(); }, 15000)
        || !texture->ready())
    {
        qCritical() << "Re-enabled waves must resume:" << texture->errorString();
        return 1;
    }
    texture->setWavesEnabled(false);
    object.reset();
    return 0;
}

static int testTerrainLandUse()
{
    qmlRegisterType<TerrainGeometry>("HMIIOS.Terrain", 1, 0, "TerrainGeometry");
    qmlRegisterType<TerrainLandUseGeometry>("HMIIOS.Terrain", 1, 0, "TerrainLandUseGeometry");
    qmlRegisterType<TerrainBuildingLabelItem>("HMIIOS.Terrain", 1, 0, "TerrainBuildingLabelItem");
    qmlRegisterType<OceanFftTexture>("HMIIOS.Terrain", 1, 0, "OceanFftTexture");
    qmlRegisterType<AircraftGeometry>("HMIIOS.Terrain", 1, 0, "AircraftGeometry");
    qmlRegisterType<TerrainRoadGeometry>("HMIIOS.Terrain", 1, 0, "TerrainRoadGeometry");
    qmlRegisterType<TerrainFlightTrailGeometry>("HMIIOS.Terrain", 1, 0, "TerrainFlightTrailGeometry");

    QQmlEngine engine;
    TestController controller;
    TestConfigService config;
    TestBusService buses;
    TestFlightService flights;
    MapViewModel map;
    if (!config.setValue(QStringLiteral("display"), QStringLiteral("terrainWaves"), QStringLiteral("false")))
        return 1;
    map.setDisplayLayer(1ULL << 6, true);
    map.setDisplayLayer(1ULL << 7, true);
    engine.rootContext()->setContextProperty(QStringLiteral("controller"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("appConfig"), &config);
    engine.rootContext()->setContextProperty(QStringLiteral("busInfo"), &buses);
    engine.rootContext()->setContextProperty(QStringLiteral("flightTracking"), &flights);
    engine.rootContext()->setContextProperty(QStringLiteral("mapViewModel"), &map);

    QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/qml3d/TerrainPreview.qml")));
    std::unique_ptr<QObject> preview(component.create());
    if (!preview)
    {
        qCritical() << "Cannot create terrain land-use preview:" << component.errors();
        return 1;
    }
    auto* previewItem = qobject_cast<QQuickItem*>(preview.get());
    if (!previewItem)
        return 1;
    previewItem->setSize(QSizeF(800, 160));

    auto* geometry = preview->findChild<TerrainLandUseGeometry*>(QStringLiteral("terrainLandUseGeometry"));
    auto* terrain = preview->findChild<TerrainGeometry*>(QStringLiteral("terrainGeometry"));
    auto* model = preview->findChild<QObject*>(QStringLiteral("terrainLandUseModel"));
    auto* material = preview->findChild<QObject*>(QStringLiteral("terrainLandUseMaterial"));
    auto* environment = preview->findChild<QObject*>(QStringLiteral("terrainSceneEnvironment"));
    if (!geometry || !terrain || !model || !material || !environment)
    {
        qCritical() << "Terrain land-use QML objects missing:" << bool(geometry) << bool(terrain) << bool(model)
                    << bool(material) << bool(environment);
        return 1;
    }
    if (!QTest::qWaitFor([&] { return geometry->generationCount() > 0 || !geometry->errorString().isEmpty(); }, 45000))
    {
        qCritical() << "Land-use mesh generation did not finish";
        return 1;
    }
    if (!geometry->errorString().isEmpty())
    {
        qCritical() << "Land-use mesh generation failed:" << geometry->errorString();
        return 1;
    }
    if (geometry->featureCount() <= 0 || geometry->vertexData().isEmpty()
        || geometry->vertexData().size() % geometry->stride() != 0 || geometry->typeLegend().size() < 2
        || !material->property("vertexColorsEnabled").toBool()
        || material->property("emissiveFactor").value<QVector3D>().x() <= 1.0f || !model->property("visible").toBool())
    {
        qCritical() << "Land-use polygons need visible, type-colored, emissive geometry" << geometry->featureCount()
                    << geometry->typeLegend().size();
        return 1;
    }

    QSet<QRgb> legendColors;
    for (const QVariant& entry : geometry->typeLegend())
        legendColors.insert(entry.toMap().value(QStringLiteral("color")).value<QColor>().rgb());
    if (legendColors.size() != geometry->typeLegend().size())
    {
        qCritical() << "Each land-use type must have a distinct legend color";
        return 1;
    }

    auto* legendScrollView = findVisualItem(previewItem, QStringLiteral("terrainLandUseLegendScrollView"));
    auto* legendItems = findVisualItem(previewItem, QStringLiteral("terrainLandUseLegendItems"));
    auto* legendScrollBar = findVisualItem(previewItem, QStringLiteral("terrainLandUseLegendScrollBar"));
    auto* legendList = legendScrollView
                           ? qobject_cast<QQuickItem*>(legendScrollView->property("contentItem").value<QObject*>())
                           : nullptr;
    auto* legendDown =
        legendScrollBar ? findVisualItem(legendScrollBar, QStringLiteral("scrollBarIncreaseButton")) : nullptr;
    QObject* legendThumb = legendScrollBar ? legendScrollBar->property("contentItem").value<QObject*>() : nullptr;
    QObject* legendTrack = legendScrollBar ? legendScrollBar->property("background").value<QObject*>() : nullptr;
    QObject* legendTheme = legendScrollBar ? legendScrollBar->property("theme").value<QObject*>() : nullptr;
    if (legendItems)
        QMetaObject::invokeMethod(legendItems, "forceLayout");
    const bool scrollbarReady = QTest::qWaitFor(
        [&] { return legendScrollBar && legendScrollBar->isVisible() && legendDown && legendDown->isEnabled(); }, 2000);
    if (!legendList || !legendItems || !scrollbarReady || !legendThumb || !legendTrack || !legendTheme
        || legendThumb->property("color").value<QColor>()
               != legendTheme->property("scrollbarThumbColor").value<QColor>()
        || legendTrack->property("color").value<QColor>() != legendTheme->property("panelColor").value<QColor>()
        || legendItems->width() > legendScrollBar->mapToItem(legendItems, QPointF()).x() + 0.5
        || !QMetaObject::invokeMethod(legendDown, "clicked"))
    {
        qCritical() << "Land-use legend must use the themed, scrollable scrollbar" << bool(legendList)
                    << bool(legendScrollBar) << (legendScrollBar && legendScrollBar->isVisible()) << bool(legendDown)
                    << (legendDown && legendDown->isEnabled()) << bool(legendThumb) << bool(legendTheme)
                    << (legendList ? legendList->property("contentHeight") : QVariant())
                    << (legendList ? legendList->height() : -1) << geometry->typeLegend().size();
        return 1;
    }
    QCoreApplication::processEvents();
    if (legendList->property("contentY").toReal() <= 0)
        return 1;
    QColor previousThumb = legendThumb->property("color").value<QColor>();
    for (const QString& theme : {QStringLiteral("light"), QStringLiteral("highContrast")})
    {
        if (!config.setValue(QStringLiteral("app"), QStringLiteral("theme"), theme))
            return 1;
        QCoreApplication::processEvents();
        const QColor thumb = legendThumb->property("color").value<QColor>();
        if (thumb == previousThumb || thumb != legendTheme->property("scrollbarThumbColor").value<QColor>()
            || legendTrack->property("color").value<QColor>() != legendTheme->property("panelColor").value<QColor>())
        {
            qCritical() << "Land-use legend scrollbar must follow theme changes" << theme;
            return 1;
        }
        previousThumb = thumb;
    }

    const QByteArray vertexData = geometry->vertexData();
    const int stride = geometry->stride();
    const qsizetype triangleBytes = 3 * stride;
    const qsizetype triangleCount = vertexData.size() / triangleBytes;
    const qsizetype sampleStep = std::max<qsizetype>(1, triangleCount / 128);
    for (qsizetype triangle = 0; triangle < triangleCount; triangle += sampleStep)
    {
        const qsizetype offset = triangle * triangleBytes;
        float vertices[3][3];
        for (int corner = 0; corner < 3; ++corner)
            std::memcpy(vertices[corner], vertexData.constData() + offset + corner * stride, 3 * sizeof(float));
        const QVector3D center((vertices[0][0] + vertices[1][0] + vertices[2][0]) / 3,
                               (vertices[0][1] + vertices[1][1] + vertices[2][1]) / 3,
                               (vertices[0][2] + vertices[1][2] + vertices[2][2]) / 3);
        const auto hit = terrain->pickRay({center.x(), 100000, center.z()}, {0, -1, 0}, 200000, false);
        if (!hit.value(QStringLiteral("hit")).toBool()
            || hit.value(QStringLiteral("surface")).toString() != QStringLiteral("land")
            || std::abs(center.y() - hit.value(QStringLiteral("worldPosition")).value<QVector3D>().y() - 0.6f) > 0.1f)
        {
            qCritical() << "Sampled land-use triangles must follow the land surface" << center << hit;
            return 1;
        }
    }

    QQmlListReference effects(environment, "effects");
    if (effects.count() != 0)
    {
        qCritical() << "Land-use highlighting must not add scene-wide effects";
        return 1;
    }

    const QVariantList legend = geometry->typeLegend();
    const QString selectedType = legend.first().toMap().value(QStringLiteral("type")).toString();
    const QColor selectedColor = legend.first().toMap().value(QStringLiteral("color")).value<QColor>();
    auto* selectedCheckBox = findVisualItem(previewItem, QStringLiteral("terrainLandUseType_") + selectedType);
    const QByteArray allIndices = geometry->indexData();
    const int initialGenerationCount = geometry->generationCount();
    const auto countSelectedIndices = [&](const QByteArray& indices) {
        qsizetype count = 0;
        if (indices.size() % sizeof(quint32) != 0)
            return qsizetype(-1);
        for (qsizetype offset = 0; offset < indices.size(); offset += sizeof(quint32))
        {
            quint32 index;
            std::memcpy(&index, indices.constData() + offset, sizeof(index));
            const qsizetype vertexOffset = qsizetype(index) * stride;
            if (vertexOffset + stride > vertexData.size())
                return qsizetype(-1);
            float color[3];
            std::memcpy(color, vertexData.constData() + vertexOffset + 6 * sizeof(float), sizeof(color));
            if (QColor::fromRgbF(color[0], color[1], color[2]).rgb() == selectedColor.rgb())
                ++count;
        }
        return count;
    };
    const qsizetype selectedIndexCount = countSelectedIndices(allIndices);
    if (!selectedCheckBox || !selectedCheckBox->property("checked").toBool() || selectedIndexCount <= 0
        || !QMetaObject::invokeMethod(selectedCheckBox, "click"))
    {
        qCritical() << "Land-use legend must provide checked type controls" << selectedType;
        return 1;
    }
    QCoreApplication::processEvents();
    const QByteArray filteredIndices = geometry->indexData();
    if (selectedCheckBox->property("checked").toBool() || !geometry->hiddenTypes().contains(selectedType)
        || geometry->generationCount() != initialGenerationCount
        || filteredIndices.size() != allIndices.size() - selectedIndexCount * sizeof(quint32)
        || countSelectedIndices(filteredIndices) != 0 || !model->property("visible").toBool()
        || config.hiddenLandUseTypes() != QStringList{selectedType})
    {
        qCritical() << "Disabling a land-use type must remove only its triangles" << selectedType;
        return 1;
    }

    config.setRejectLandUsageFilter(true);
    if (!QMetaObject::invokeMethod(selectedCheckBox, "click"))
        return 1;
    QCoreApplication::processEvents();
    if (selectedCheckBox->property("checked").toBool() || geometry->indexData() != filteredIndices
        || !controller.statusMessage().contains(QStringLiteral("Unable to save")))
    {
        qCritical() << "Rejected land-use changes must restore the checkbox and geometry";
        return 1;
    }
    config.setRejectLandUsageFilter(false);

    const QString otherType = legend.at(1).toMap().value(QStringLiteral("type")).toString();
    std::uint64_t externalMask = ~std::uint64_t{0};
    if (!setLandUseMaskBit(externalMask, otherType, false)
        || !config.setValue(QStringLiteral("display"), QStringLiteral("landUsageMask"), QString::number(externalMask))
        || !geometry->hiddenTypes().contains(otherType) || geometry->generationCount() != initialGenerationCount
        || !selectedCheckBox->property("checked").toBool()
        || countSelectedIndices(geometry->indexData()) != selectedIndexCount
        || !QMetaObject::invokeMethod(selectedCheckBox, "click"))
        return 1;
    QCoreApplication::processEvents();
    if (selectedCheckBox->property("checked").toBool() || !geometry->hiddenTypes().contains(selectedType)
        || !geometry->hiddenTypes().contains(otherType) || config.hiddenLandUseTypes().size() != 2
        || !config.setLandUseTypeVisible(otherType, true) || geometry->indexData() != filteredIndices)
    {
        qCritical() << "External land-use configuration must be preserved";
        return 1;
    }

    for (const QVariant& entry : legend)
        if (!config.setLandUseTypeVisible(entry.toMap().value(QStringLiteral("type")).toString(), false))
        {
            qCritical() << "Every mapped land-use type needs a filter bit" << entry;
            return 1;
        }
    QCoreApplication::processEvents();
    auto* legendItem = findVisualItem(previewItem, QStringLiteral("terrainLandUseLegend"));
    if (!legendItem || !legendItem->isVisible() || !geometry->vertexData().isEmpty() || !geometry->indexData().isEmpty()
        || geometry->visibleVertexCount() != 0 || model->property("visible").toBool() || effects.count() != 0)
    {
        qCritical() << "The legend must remain available when every land-use type is hidden";
        return 1;
    }
    if (!QMetaObject::invokeMethod(selectedCheckBox, "click"))
        return 1;
    QCoreApplication::processEvents();
    if (!selectedCheckBox->property("checked").toBool() || geometry->visibleVertexCount() != selectedIndexCount
        || countSelectedIndices(geometry->indexData()) != selectedIndexCount || !model->property("visible").toBool()
        || effects.count() != 0)
    {
        qCritical() << "Re-enabling a land-use type must restore its triangles" << selectedType;
        return 1;
    }
    for (const QVariant& entry : legend)
        config.setLandUseTypeVisible(entry.toMap().value(QStringLiteral("type")).toString(), true);
    if (geometry->indexData() != allIndices || geometry->generationCount() != initialGenerationCount)
    {
        qCritical() << "Restoring land-use types must not regenerate or change the mesh";
        return 1;
    }

    if (!QMetaObject::invokeMethod(selectedCheckBox, "click"))
        return 1;
    map.setDisplayLayer(1ULL << 6, false);
    map.setDisplayLayer(1ULL << 7, false);
    QCoreApplication::processEvents();
    if (model->property("visible").toBool() || effects.count() != 0)
    {
        qCritical() << "Disabling the Land Usage filter must hide polygons";
        return 1;
    }
    map.setDisplayLayer(1ULL << 6, true);
    QCoreApplication::processEvents();
    if (selectedCheckBox->property("checked").toBool() || !geometry->hiddenTypes().contains(selectedType)
        || geometry->generationCount() != initialGenerationCount || !model->property("visible").toBool())
    {
        qCritical() << "Land-use type choices must survive toggling the layer";
        return 1;
    }

    preview.reset(component.create());
    if (!preview)
        return 1;
    previewItem = qobject_cast<QQuickItem*>(preview.get());
    geometry = preview->findChild<TerrainLandUseGeometry*>(QStringLiteral("terrainLandUseGeometry"));
    model = preview->findChild<QObject*>(QStringLiteral("terrainLandUseModel"));
    if (!previewItem || !geometry || !model || !geometry->hiddenTypes().contains(selectedType))
    {
        qCritical() << "Land-use selections must be restored before mesh generation";
        return 1;
    }
    previewItem->setSize(QSizeF(800, 160));
    if (!QTest::qWaitFor([&] { return geometry->generationCount() > 0 || !geometry->errorString().isEmpty(); }, 45000)
        || !geometry->errorString().isEmpty())
        return 1;
    selectedCheckBox = findVisualItem(previewItem, QStringLiteral("terrainLandUseType_") + selectedType);
    if (!selectedCheckBox || selectedCheckBox->property("checked").toBool() || geometry->indexData() != filteredIndices)
    {
        qCritical() << "Recreated land-use previews must apply saved selections";
        return 1;
    }
    if (!config.setValue(QStringLiteral("display"), QStringLiteral("landUsageMask"), QStringLiteral("0"))
        || !geometry->indexData().isEmpty() || model->property("visible").toBool())
    {
        qCritical() << "External configuration must allow hiding all land-use types";
        return 1;
    }
    preview.reset(component.create());
    if (!preview)
        return 1;
    geometry = preview->findChild<TerrainLandUseGeometry*>(QStringLiteral("terrainLandUseGeometry"));
    model = preview->findChild<QObject*>(QStringLiteral("terrainLandUseModel"));
    if (!geometry || !model
        || !QTest::qWaitFor([&] { return geometry->generationCount() > 0 || !geometry->errorString().isEmpty(); },
                            45000)
        || !geometry->errorString().isEmpty() || !geometry->indexData().isEmpty()
        || model->property("visible").toBool())
    {
        qCritical() << "Recreated land-use previews must restore an all-hidden filter";
        return 1;
    }
    return 0;
}
#endif

static int runBootstrapTests(int argc, char* argv[])
{
    if (std::any_of(argv + 1, argv + argc, [](const char* argument) {
            return std::strcmp(argument, "--terrain-preview") == 0 || std::strcmp(argument, "--terrain-map-water") == 0;
        }))
    {
        QSurfaceFormat format;
        format.setRenderableType(QSurfaceFormat::OpenGL);
        format.setProfile(QSurfaceFormat::CoreProfile);
        format.setVersion(3, 3);
        format.setSamples(4);
        format.setDepthBufferSize(24);
        format.setStencilBufferSize(8);
        QSurfaceFormat::setDefaultFormat(format);
    }
    QGuiApplication application(argc, argv);
    const QStringList arguments = application.arguments();
#ifdef HMIIOS_ENABLE_3D_TERRAIN
    if (arguments.contains(QStringLiteral("--ocean-fft")))
        return testOceanFft();
    if (arguments.contains(QStringLiteral("--terrain-land-use")))
        return testTerrainLandUse();
    if (arguments.contains(QStringLiteral("--building-streaming")))
        return testBuildingStreaming(false, false);
    if (arguments.contains(QStringLiteral("--building-streaming-invalid")))
        return testBuildingStreaming(false, true);
    if (arguments.contains(QStringLiteral("--building-streaming-close")))
        return testBuildingStreaming(false, false, true);
    if (arguments.contains(QStringLiteral("--building-streaming-real")))
        return testBuildingStreaming(true, false);
    if (arguments.contains(QStringLiteral("--terrain-bus-routes")))
        return testBuildingStreaming(false, false, false, true);
#endif
    const bool terrainTest = arguments.contains(QStringLiteral("--terrain-preview"));
    const bool terrainMapTest = arguments.contains(QStringLiteral("--terrain-map-water"));
    const bool buildingLabelBenchmark = arguments.contains(QStringLiteral("--benchmark-building-labels"));
    if (buildingLabelBenchmark && !terrainTest)
    {
        qCritical() << "--benchmark-building-labels requires --terrain-preview";
        return 1;
    }
#ifndef HMIIOS_TERRAIN_MAP_TEST
    if (terrainMapTest || buildingLabelBenchmark)
    {
        qCritical() << "The terrain map rendering test requires 3D terrain and shapelib";
        return 1;
    }
#endif
    QString outputImage;
    const int outputArgument = arguments.indexOf(QStringLiteral("--preview-output"));
    if (outputArgument >= 0)
    {
        if ((!terrainTest && !terrainMapTest) || outputArgument + 1 >= arguments.size()
            || arguments[outputArgument + 1].isEmpty() || arguments[outputArgument + 1].startsWith(QLatin1String("--")))
        {
            qCritical() << "--preview-output requires a terrain rendering test and an image path";
            return 1;
        }
        outputImage = arguments[outputArgument + 1];
    }
    TestConfigService config;
    TestBusService buses;
    TestFlightService flights;
    MapViewModel map;
    TestController controller;
#ifdef HMIIOS_TERRAIN_MAP_TEST
    if ((terrainMapTest || buildingLabelBenchmark) && !controller.loadTerrainMap())
        return 1;
    if (buildingLabelBenchmark
        && !config.setValue(QStringLiteral("display"), QStringLiteral("terrainWaves"), QStringLiteral("false")))
        return 1;
#endif
    QTranslator translator;
    if (!translator.load(QStringLiteral(":/hmiios2014/hmiios2014_zh.qm")))
    {
        return 1;
    }
    application.installTranslator(&translator);

    qmlRegisterType<TestMapRenderer>("HMIIOS", 1, 0, "MapRenderer");
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("appConfig"), &config);
    engine.rootContext()->setContextProperty(QStringLiteral("busInfo"), &buses);
    engine.rootContext()->setContextProperty(QStringLiteral("flightTracking"), &flights);
    engine.rootContext()->setContextProperty(QStringLiteral("mapViewModel"), &map);
    engine.rootContext()->setContextProperty(QStringLiteral("controller"), &controller);
#ifdef HMIIOS_ENABLE_3D_TERRAIN
    qmlRegisterType<TerrainGeometry>("HMIIOS.Terrain", 1, 0, "TerrainGeometry");
    qmlRegisterType<TerrainBuildingLabelItem>("HMIIOS.Terrain", 1, 0, "TerrainBuildingLabelItem");
    qmlRegisterType<OceanFftTexture>("HMIIOS.Terrain", 1, 0, "OceanFftTexture");
    qmlRegisterType<AircraftGeometry>("HMIIOS.Terrain", 1, 0, "AircraftGeometry");
    qmlRegisterType<TerrainRoadGeometry>("HMIIOS.Terrain", 1, 0, "TerrainRoadGeometry");
    qmlRegisterType<TerrainLandUseGeometry>("HMIIOS.Terrain", 1, 0, "TerrainLandUseGeometry");
    qmlRegisterType<TerrainFlightTrailGeometry>("HMIIOS.Terrain", 1, 0, "TerrainFlightTrailGeometry");
    engine.rootContext()->setContextProperty(QStringLiteral("terrain3DAvailable"), true);
    if (terrainTest && !testTerrainCameraPersistence(engine, config))
        return 79;
#else
    engine.rootContext()->setContextProperty(QStringLiteral("terrain3DAvailable"), false);
#endif
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));

    if (engine.rootObjects().size() != 1)
    {
        return 2;
    }

    QObject* root = engine.rootObjects().constFirst();
    if (root->property("configuration").value<QObject*>() != &config
        || root->property("buses").value<QObject*>() != &buses
        || root->property("flights").value<QObject*>() != &flights || root->property("map").value<QObject*>() != &map
        || !root->findChild<QObject*>(QStringLiteral("mapViewport")))
    {
        return 3;
    }
    QObject* themeObject = root->findChild<QObject*>(QStringLiteral("appTheme"));
    QObject* themeMenu = root->findChild<QObject*>(QStringLiteral("themeMenu"));
    QObject* darkThemeMenuItem = root->findChild<QObject*>(QStringLiteral("darkThemeMenuItem"));
    QObject* lightThemeMenuItem = root->findChild<QObject*>(QStringLiteral("lightThemeMenuItem"));
    QObject* highContrastThemeMenuItem = root->findChild<QObject*>(QStringLiteral("highContrastThemeMenuItem"));
    QObject* autoZoomToolButton = root->findChild<QObject*>(QStringLiteral("autoZoomToolButton"));
    if (!themeObject || !themeMenu || !darkThemeMenuItem || !lightThemeMenuItem || !highContrastThemeMenuItem
        || !autoZoomToolButton || themeMenu->property("title").toString() != QStringLiteral("主题")
        || darkThemeMenuItem->property("text").toString() != QStringLiteral("深色")
        || lightThemeMenuItem->property("text").toString() != QStringLiteral("浅色")
        || highContrastThemeMenuItem->property("text").toString() != QStringLiteral("高对比度")
        || themeObject->property("currentTheme").toString() != QStringLiteral("dark")
        || themeObject->property("surfaceColor").value<QColor>() != QColor(QStringLiteral("#202a33"))
        || QQmlProperty(autoZoomToolButton, QStringLiteral("icon.color")).read().value<QColor>()
               != QColor(QStringLiteral("#e6edf3")))
    {
        return 24;
    }
    if (!config.setValue(QStringLiteral("app"), QStringLiteral("theme"), QStringLiteral("light")))
    {
        return 25;
    }
    QCoreApplication::processEvents();
    if (themeObject->property("currentTheme").toString() != QStringLiteral("light")
        || themeObject->property("surfaceColor").value<QColor>() != QColor(QStringLiteral("#f1f3f5"))
        || QQmlProperty(autoZoomToolButton, QStringLiteral("icon.color")).read().value<QColor>()
               != QColor(QStringLiteral("#1d2730"))
        || !lightThemeMenuItem->property("checked").toBool())
    {
        return 26;
    }
    if (!config.setValue(QStringLiteral("app"), QStringLiteral("theme"), QStringLiteral("highContrast")))
    {
        return 27;
    }
    QCoreApplication::processEvents();
    if (themeObject->property("currentTheme").toString() != QStringLiteral("highContrast")
        || themeObject->property("surfaceColor").value<QColor>() != QColor(Qt::black)
        || themeObject->property("highlightColor").value<QColor>() != QColor(Qt::yellow)
        || QQmlProperty(autoZoomToolButton, QStringLiteral("icon.color")).read().value<QColor>() != QColor(Qt::white)
        || !highContrastThemeMenuItem->property("checked").toBool())
    {
        return 28;
    }
    if (!config.setValue(QStringLiteral("app"), QStringLiteral("theme"), QStringLiteral("dark")))
    {
        return 29;
    }
    QCoreApplication::processEvents();
    auto* rootItem = qobject_cast<QQuickItem*>(root);
    if (!rootItem)
    {
        return 7;
    }
    if (!root->findChild<QObject*>(QStringLiteral("customTitleBar"))
        || !root->findChild<QObject*>(QStringLiteral("minimizeWindowButton"))
        || !root->findChild<QObject*>(QStringLiteral("maximizeWindowButton"))
        || !root->findChild<QObject*>(QStringLiteral("closeWindowButton"))
        || !root->findChild<QObject*>(QStringLiteral("bottomRightResizeHandle")))
    {
        return 20;
    }
    const QStringList iconButtons = {
        QStringLiteral("fullscreenToolButton"), QStringLiteral("normalScreenToolButton"),
        QStringLiteral("centerMapToolButton"),  QStringLiteral("mapLayerFilterToolButton"),
        QStringLiteral("selectToolButton"),     QStringLiteral("eblToolButton"),
        QStringLiteral("autoZoomToolButton"),   QStringLiteral("autoSwingToolButton"),
        QStringLiteral("shaderToysToolButton"),
    };
    for (const QString& name : iconButtons)
    {
        QObject* button = root->findChild<QObject*>(name);
        const QUrl iconSource = button ? QQmlProperty(button, QStringLiteral("icon.source")).read().toUrl() : QUrl();
        if (!button || !button->property("text").toString().isEmpty() || iconSource.isEmpty()
            || !iconSource.toString().contains(QStringLiteral("/toolbar/")))
        {
            return 22;
        }
    }
    const QStringList toolbarIcons = {
        QStringLiteral("fullscreen.svg"),   QStringLiteral("windowed.svg"),   QStringLiteral("center-map.svg"),
        QStringLiteral("layer-filter.svg"), QStringLiteral("select.svg"),     QStringLiteral("ebl.svg"),
        QStringLiteral("auto-zoom.svg"),    QStringLiteral("auto-swing.svg"), QStringLiteral("shader-toys.svg"),
        QStringLiteral("terrain-3d.svg"),
    };
    for (const QString& icon : toolbarIcons)
    {
        QImageReader reader(QStringLiteral(":/hmiios2014/toolbar/") + icon);
        if (!reader.canRead() || reader.size() != QSize(24, 24) || reader.read().isNull())
        {
            qCritical() << "Cannot render toolbar SVG icon:" << icon;
            return 23;
        }
    }
    QQuickWindow window;
    window.resize(900, 600);
    if (terrainTest || terrainMapTest)
        window.setScreen(QGuiApplication::primaryScreen());
    rootItem->setParentItem(window.contentItem());
    rootItem->setWidth(900);
    rootItem->setHeight(600);
    window.show();
    QCoreApplication::processEvents();

    QQuickItem* sideToolbar = findVisualItem(rootItem, QStringLiteral("sideToolbar"));
    QQuickItem* mapViewport = findVisualItem(rootItem, QStringLiteral("mapViewport"));
    QQuickItem* mapFilterPanel = findVisualItem(rootItem, QStringLiteral("mapFilterPanel"));
    if (!sideToolbar || !mapViewport || !mapViewport->clip() || !mapFilterPanel || !mapFilterPanel->isVisible()
        || sideToolbar->height() <= sideToolbar->width()
        || sideToolbar->mapToItem(rootItem, QPointF()).x() >= mapViewport->mapToItem(rootItem, QPointF()).x()
        || mapFilterPanel->mapToItem(rootItem, QPointF()).x() <= mapViewport->mapToItem(rootItem, QPointF()).x())
    {
        return 21;
    }
    if (terrainTest)
        return testTerrainPreview(window, rootItem, mapViewport, controller, outputImage);
#ifdef HMIIOS_TERRAIN_MAP_TEST
    if (terrainMapTest)
        return testTerrainMapWater(window, rootItem, mapViewport, map, outputImage);
#endif
    auto* terrainLoader = root->findChild<QQuickItem*>(QStringLiteral("terrain3DLoader"));
    auto* terrainButton = root->findChild<QQuickItem*>(QStringLiteral("terrain3DToolButton"));
    if (!terrainLoader || !terrainButton || terrainLoader->property("active").toBool()
        || terrainLoader->property("item").value<QObject*>() || root->property("terrain3DActive").toBool()
        || terrainButton->isVisible() != root->property("terrain3DSupported").toBool())
    {
        qCritical() << "The default 2D interface must not instantiate a 3D scene";
        return 48;
    }

    rootItem->setHeight(300);
    QCoreApplication::processEvents();
    QQuickItem* filterScrollView = findVisualItem(mapFilterPanel, QStringLiteral("mapFilterScrollView"));
    QQuickItem* filterList =
        filterScrollView ? qobject_cast<QQuickItem*>(filterScrollView->property("contentItem").value<QObject*>())
                         : nullptr;
    QQuickItem* filterScrollBar = findVisualItem(mapFilterPanel, QStringLiteral("mapFilterScrollBar"));
    QQuickItem* filterUp =
        filterScrollBar ? findVisualItem(filterScrollBar, QStringLiteral("scrollBarDecreaseButton")) : nullptr;
    QQuickItem* filterDown =
        filterScrollBar ? findVisualItem(filterScrollBar, QStringLiteral("scrollBarIncreaseButton")) : nullptr;
    QObject* filterThumb = filterScrollBar ? filterScrollBar->property("contentItem").value<QObject*>() : nullptr;
    QObject* filterTrack = filterScrollBar ? filterScrollBar->property("background").value<QObject*>() : nullptr;
    QQuickItem* landFilter = findVisualItem(mapFilterPanel, QStringLiteral("mapFilterCheckBox_land"));
    if (!filterList || !filterScrollBar || !filterScrollBar->isVisible() || !filterUp || !filterDown || !filterThumb
        || !filterTrack || !landFilter
        || filterThumb->property("color").value<QColor>()
               != themeObject->property("scrollbarThumbColor").value<QColor>()
        || filterTrack->property("color").value<QColor>().alpha() != 0
        || landFilter->width() > filterScrollBar->mapToItem(filterList, QPointF()).x() + 0.5 || filterUp->isEnabled()
        || !filterDown->isEnabled())
    {
        return 40;
    }
    if (!QMetaObject::invokeMethod(landFilter, "click") || controller.lastDisplayGroup() != QStringLiteral("land")
        || controller.lastDisplayGroupState() != landFilter->property("checkState").toInt()
        || !QMetaObject::invokeMethod(filterDown, "clicked"))
    {
        return 41;
    }
    QCoreApplication::processEvents();
    if (filterList->property("contentY").toReal() <= 0 || !filterUp->isEnabled()
        || !QMetaObject::invokeMethod(filterUp, "clicked"))
    {
        return 42;
    }
    QCoreApplication::processEvents();
    if (filterList->property("contentY").toReal() != 0
        || !config.setValue(QStringLiteral("app"), QStringLiteral("theme"), QStringLiteral("light")))
    {
        return 43;
    }
    QCoreApplication::processEvents();
    if (filterThumb->property("color").value<QColor>() != themeObject->property("scrollbarThumbColor").value<QColor>()
        || !config.setValue(QStringLiteral("app"), QStringLiteral("theme"), QStringLiteral("dark")))
    {
        return 44;
    }
    rootItem->setHeight(900);
    QCoreApplication::processEvents();
    if (filterScrollBar->isVisible() || filterUp->isVisible() || filterDown->isVisible())
    {
        return 45;
    }
    const QVariant originalFilters = mapFilterPanel->property("filters");
    QVariantList wideFilters;
    for (int i = 0; i < 15; ++i)
    {
        wideFilters.append(QVariantMap{{QStringLiteral("key"), QString::number(i)},
                                       {QStringLiteral("label"), QString(100, QLatin1Char('W'))}});
    }
    if (!mapFilterPanel->setProperty("filters", wideFilters))
    {
        qCritical() << "Unable to set wide map filters";
        return 46;
    }
    rootItem->setHeight(300);
    QQuickItem* filterHorizontalBar = findVisualItem(mapFilterPanel, QStringLiteral("mapFilterHorizontalScrollBar"));
    QQuickItem* filterLeft =
        filterHorizontalBar ? findVisualItem(filterHorizontalBar, QStringLiteral("scrollBarDecreaseButton")) : nullptr;
    QQuickItem* filterRight =
        filterHorizontalBar ? findVisualItem(filterHorizontalBar, QStringLiteral("scrollBarIncreaseButton")) : nullptr;
    const bool wideLayoutReady = QTest::qWaitFor(
        [&] {
            return filterHorizontalBar && filterHorizontalBar->isVisible() && filterScrollBar->isVisible()
                   && filterList->property("contentWidth").toReal() > filterList->width();
        },
        2000);
    if (!wideLayoutReady || !filterLeft || !filterRight || filterLeft->isEnabled() || !filterRight->isEnabled()
        || filterHorizontalBar->mapToItem(filterScrollBar, QPointF()).x() + filterHorizontalBar->width() > 0.5
        || !QMetaObject::invokeMethod(filterRight, "clicked") || filterList->property("contentX").toReal() <= 0
        || !QMetaObject::invokeMethod(filterLeft, "clicked") || filterList->property("contentX").toReal() != 0)
    {
        qCritical() << "Map filter horizontal scrolling:"
                    << "horizontal bar" << filterHorizontalBar << "vertical visible" << filterScrollBar->isVisible()
                    << "left" << filterLeft << "right" << filterRight << "content width"
                    << filterList->property("contentWidth") << "viewport width" << filterList->width() << "content x"
                    << filterList->property("contentX");
        return 46;
    }
    if (!mapFilterPanel->setProperty("filters", originalFilters))
    {
        qCritical() << "Unable to restore map filters";
        return 47;
    }
    rootItem->setHeight(600);
    if (!QTest::qWaitFor([&] { return !filterHorizontalBar->isVisible(); }, 2000))
    {
        return 47;
    }

    QObject* windowMenu = root->findChild<QObject*>(QStringLiteral("windowMenu"));
    if (!windowMenu || windowMenu->property("title").toString() != QStringLiteral("窗口"))
    {
        return 4;
    }
    QObject* gfxEffectMenu = root->findChild<QObject*>(QStringLiteral("gfxEffectMenu"));
    QObject* autoZoomMenuItem = root->findChild<QObject*>(QStringLiteral("autoZoomMenuItem"));
    QObject* autoSwingMenuItem = root->findChild<QObject*>(QStringLiteral("autoSwingMenuItem"));
    QObject* shaderToysMenuItem = root->findChild<QObject*>(QStringLiteral("shaderToysMenuItem"));
    if (!gfxEffectMenu || !autoZoomMenuItem || !autoSwingMenuItem || !shaderToysMenuItem
        || gfxEffectMenu->property("title").toString() != QStringLiteral("显示效果"))
    {
        return 17;
    }
    QObject* translatedAntialiasMenu = root->findChild<QObject*>(QStringLiteral("terrainAntialiasingMenu"));
    if (!translatedAntialiasMenu
        || translatedAntialiasMenu->property("title").toString() != QStringLiteral("3D 抗锯齿"))
        return 17;
    QObject* ambientOcclusionMenuItem = root->findChild<QObject*>(QStringLiteral("terrainAmbientOcclusionMenuItem"));
    if (!ambientOcclusionMenuItem
        || ambientOcclusionMenuItem->property("text").toString() != QStringLiteral("3D 环境光遮蔽"))
        return 17;
    QObject* wavesMenuItem = root->findChild<QObject*>(QStringLiteral("terrainWavesMenuItem"));
    if (!wavesMenuItem || wavesMenuItem->property("text").toString() != QStringLiteral("3D 海浪"))
        return 17;
    QTranslator englishTranslator;
    if (!englishTranslator.load(QStringLiteral(":/hmiios2014/hmiios2014_en.qm")))
    {
        return 18;
    }
    application.removeTranslator(&translator);
    application.installTranslator(&englishTranslator);
    engine.retranslate();
    if (gfxEffectMenu->property("title").toString() != QStringLiteral("Gfx Effect")
        || autoZoomMenuItem->property("text").toString() != QStringLiteral("Auto Zoom")
        || autoSwingMenuItem->property("text").toString() != QStringLiteral("Auto Swing")
        || shaderToysMenuItem->property("text").toString() != QStringLiteral("Shader Toys")
        || ambientOcclusionMenuItem->property("text").toString() != QStringLiteral("3D Ambient Occlusion")
        || wavesMenuItem->property("text").toString() != QStringLiteral("3D Sea Waves"))
    {
        return 19;
    }
#ifdef HMIIOS_ENABLE_3D_TERRAIN
    if (!ambientOcclusionMenuItem->property("enabled").toBool() || !wavesMenuItem->property("enabled").toBool())
        return 19;
    for (const bool enabled : {false, true})
    {
        if (!QMetaObject::invokeMethod(ambientOcclusionMenuItem, "click")
            || ambientOcclusionMenuItem->property("checked").toBool() != enabled
            || config.values().value(QStringLiteral("display.terrainAmbientOcclusion")).toString()
                   != (enabled ? QStringLiteral("true") : QStringLiteral("false")))
            return 19;
    }
    for (const bool enabled : {false, true})
    {
        if (!QMetaObject::invokeMethod(wavesMenuItem, "click") || wavesMenuItem->property("checked").toBool() != enabled
            || config.values().value(QStringLiteral("display.terrainWaves")).toString()
                   != (enabled ? QStringLiteral("true") : QStringLiteral("false")))
            return 19;
    }
    QObject* antialiasMenu = root->findChild<QObject*>(QStringLiteral("terrainAntialiasingMenu"));
    const std::array<std::pair<const char*, const char*>, 5> antialiasOptions{{{"terrainAntialiasingOff", "0"},
                                                                               {"terrainAntialiasingFxaa", "1"},
                                                                               {"terrainAntialiasing2x", "2"},
                                                                               {"terrainAntialiasing4x", "4"},
                                                                               {"terrainAntialiasing8x", "8"}}};
    if (!antialiasMenu || antialiasMenu->property("title").toString() != QStringLiteral("3D Antialiasing")
        || antialiasMenu->property("visible").toBool() || !antialiasMenu->property("enabled").toBool())
        return 19;
    for (const auto& option : antialiasOptions)
    {
        QObject* selected = root->findChild<QObject*>(QString::fromLatin1(option.first));
        if (!selected || !QMetaObject::invokeMethod(selected, "click")
            || config.values().value(QStringLiteral("display.terrainAntialiasing")).toString()
                   != QString::fromLatin1(option.second))
            return 19;
        for (const auto& candidate : antialiasOptions)
        {
            QObject* item = root->findChild<QObject*>(QString::fromLatin1(candidate.first));
            if (!item || item->property("checked").toBool() != (item == selected))
                return 19;
        }
        if (!QMetaObject::invokeMethod(selected, "click") || !selected->property("checked").toBool())
            return 19;
    }
#else
    if (ambientOcclusionMenuItem->property("enabled").toBool() || wavesMenuItem->property("enabled").toBool())
        return 19;
    QObject* antialiasMenu = root->findChild<QObject*>(QStringLiteral("terrainAntialiasingMenu"));
    if (!antialiasMenu || antialiasMenu->property("enabled").toBool() || antialiasMenu->property("visible").toBool())
        return 19;
#endif
    const QColor menuTextColor = QQmlProperty(windowMenu, QStringLiteral("palette.windowText")).read().value<QColor>();
    if (menuTextColor.lightness() < 150)
    {
        return 6;
    }

    QObject* configurationMenuItem = root->findChild<QObject*>(QStringLiteral("configurationMenuItem"));
    QObject* configurationDialog = root->findChild<QObject*>(QStringLiteral("configurationDialog"));
    QObject* debugMenu = root->findChild<QObject*>(QStringLiteral("debugMenu"));
    QObject* vsyncMenuItem = root->findChild<QObject*>(QStringLiteral("vsyncMenuItem"));
    if (!vsyncMenuItem || !vsyncMenuItem->property("checked").toBool()
        || !QMetaObject::invokeMethod(vsyncMenuItem, "click") || controller.vsyncEnabled())
    {
        return 24;
    }
    controller.setVsyncEnabled(true);
    if (!vsyncMenuItem->property("checked").toBool())
    {
        return 25;
    }
    if (!configurationMenuItem || !configurationDialog || !debugMenu
        || !QMetaObject::invokeMethod(configurationDialog, "open"))
    {
        return 11;
    }
    QCoreApplication::processEvents();
    if (!configurationDialog->property("visible").toBool())
    {
        return 12;
    }
    auto* configurationContent =
        qobject_cast<QQuickItem*>(configurationDialog->property("contentItem").value<QObject*>());
    QQuickItem* languageConfigField =
        configurationContent ? findVisualItem(configurationContent, QStringLiteral("configurationField_app_language"))
                             : nullptr;
    if (!languageConfigField)
    {
        return 13;
    }
    if (languageConfigField->property("text").toString() != QStringLiteral("en"))
    {
        return 14;
    }
    QQuickItem* configurationScrollBar = findVisualItem(configurationContent, QStringLiteral("configurationScrollBar"));
    QQuickItem* scrollUpButton = configurationScrollBar
                                     ? findVisualItem(configurationScrollBar, QStringLiteral("scrollBarDecreaseButton"))
                                     : nullptr;
    QQuickItem* scrollDownButton =
        configurationScrollBar ? findVisualItem(configurationScrollBar, QStringLiteral("scrollBarIncreaseButton"))
                               : nullptr;
    QObject* scrollUpGlyph = scrollUpButton ? scrollUpButton->property("contentItem").value<QObject*>() : nullptr;
    QObject* scrollDownGlyph = scrollDownButton ? scrollDownButton->property("contentItem").value<QObject*>() : nullptr;
    QObject* scrollBarTrack =
        configurationScrollBar ? configurationScrollBar->property("background").value<QObject*>() : nullptr;
    if (!scrollUpGlyph || !scrollDownGlyph || !scrollBarTrack || scrollUpGlyph->property("text").toString().isEmpty()
        || scrollDownGlyph->property("text").toString().isEmpty()
        || scrollUpGlyph->property("color").value<QColor>().lightness() < 150
        || scrollDownGlyph->property("color").value<QColor>().lightness() < 150
        || scrollBarTrack->property("color").value<QColor>().alpha() != 0)
    {
        return 16;
    }
    languageConfigField->setProperty("text", QStringLiteral("zh"));
    if (!QMetaObject::invokeMethod(languageConfigField, "editingFinished")
        || config.values().value(QStringLiteral("app.language")).toString() != QStringLiteral("zh"))
    {
        return 15;
    }
    QMetaObject::invokeMethod(configurationDialog, "close");

    QObject* busRequestDialog = root->findChild<QObject*>(QStringLiteral("busRequestDialog"));
    QObject* requestSubmitButton = root->findChild<QObject*>(QStringLiteral("requestSubmitButton"));
    if (!busRequestDialog || !requestSubmitButton)
    {
        return 5;
    }
    QObject* buttonText = requestSubmitButton->property("contentItem").value<QObject*>();
    QObject* buttonBackground = requestSubmitButton->property("background").value<QObject*>();
    if (!buttonText || !buttonBackground || buttonText->property("color").value<QColor>().lightness() < 150
        || buttonBackground->property("color").value<QColor>().lightness() > 150)
    {
        return 10;
    }

    const QStringList arrivalCells = {
        QStringLiteral("arrivalHeaderService"), QStringLiteral("arrivalHeaderFirst"),
        QStringLiteral("arrivalHeaderSecond"),  QStringLiteral("arrivalHeaderThird"),
        QStringLiteral("arrivalDataService"),   QStringLiteral("arrivalDataFirst"),
        QStringLiteral("arrivalDataSecond"),    QStringLiteral("arrivalDataThird"),
    };
    QList<QQuickItem*> cellItems;
    for (const QString& cellName : arrivalCells)
    {
        QQuickItem* cell = findVisualItem(rootItem, cellName);
        if (!cell)
        {
            return 8;
        }
        cellItems.append(cell);
    }
    for (int column = 0; column < 4; ++column)
    {
        if (qAbs(cellItems.at(column)->width() - cellItems.at(column + 4)->width()) > 0.5
            || qAbs(cellItems.at(column)->mapToItem(rootItem, QPointF()).x()
                    - cellItems.at(column + 4)->mapToItem(rootItem, QPointF()).x())
                   > 0.5)
        {
            return 9;
        }
    }

    QQuickItem* arrivalList = findVisualItem(rootItem, QStringLiteral("arrivalListView"));
    QQuickItem* horizontalScrollBar = findVisualItem(rootItem, QStringLiteral("arrivalHorizontalScrollBar"));
    QQuickItem* verticalScrollBar = findVisualItem(rootItem, QStringLiteral("arrivalVerticalScrollBar"));
    if (!arrivalList || !horizontalScrollBar || !verticalScrollBar)
    {
        return 30;
    }
    QQuickItem* scrollUp = findVisualItem(verticalScrollBar, QStringLiteral("scrollBarDecreaseButton"));
    QQuickItem* scrollDown = findVisualItem(verticalScrollBar, QStringLiteral("scrollBarIncreaseButton"));
    QQuickItem* scrollLeft = findVisualItem(horizontalScrollBar, QStringLiteral("scrollBarDecreaseButton"));
    QQuickItem* scrollRight = findVisualItem(horizontalScrollBar, QStringLiteral("scrollBarIncreaseButton"));
    if (!scrollUp || !scrollDown || !scrollLeft || !scrollRight)
    {
        return 30;
    }

    const qreal initialArrivalWidth = arrivalList->width();
    rootItem->setWidth(1400);
    if (!QTest::qWaitFor(
            [&] {
                return arrivalList->width() > initialArrivalWidth
                       && arrivalList->property("contentWidth").toReal() <= arrivalList->width()
                       && !horizontalScrollBar->isVisible() && !scrollLeft->isVisible() && !scrollRight->isVisible();
            },
            2000))
    {
        qCritical() << "Arrival table did not fit the wide layout:"
                    << "content width" << arrivalList->property("contentWidth") << "viewport width"
                    << arrivalList->width() << "scrollbar visible" << horizontalScrollBar->isVisible();
        return 31;
    }

    const qreal wideArrivalWidth = arrivalList->width();
    rootItem->setWidth(600);
    if (!QTest::qWaitFor(
            [&] {
                return arrivalList->width() < wideArrivalWidth
                       && arrivalList->property("contentWidth").toReal() > arrivalList->width()
                       && horizontalScrollBar->isVisible() && scrollLeft->isVisible() && scrollRight->isVisible();
            },
            2000))
    {
        qCritical() << "Arrival table did not overflow the narrow layout:"
                    << "content width" << arrivalList->property("contentWidth") << "viewport width"
                    << arrivalList->width() << "scrollbar visible" << horizontalScrollBar->isVisible()
                    << "left arrow visible" << scrollLeft->isVisible() << "right arrow visible"
                    << scrollRight->isVisible();
        return 32;
    }

    if (scrollUp->isEnabled() || !scrollDown->isEnabled() || scrollLeft->isEnabled() || !scrollRight->isEnabled()
        || !QMetaObject::invokeMethod(scrollDown, "clicked") || !QMetaObject::invokeMethod(scrollRight, "clicked"))
    {
        return 34;
    }
    QCoreApplication::processEvents();
    if (arrivalList->property("contentY").toReal() <= 0 || arrivalList->property("contentX").toReal() <= 0
        || !scrollUp->isEnabled() || !scrollLeft->isEnabled() || !QMetaObject::invokeMethod(scrollUp, "clicked")
        || !QMetaObject::invokeMethod(scrollLeft, "clicked"))
    {
        return 35;
    }
    QCoreApplication::processEvents();
    if (arrivalList->property("contentY").toReal() != 0 || arrivalList->property("contentX").toReal() != 0)
    {
        return 36;
    }

    const qreal narrowArrivalWidth = arrivalList->width();
    rootItem->setWidth(1400);
    if (!QTest::qWaitFor(
            [&] {
                return arrivalList->width() > narrowArrivalWidth
                       && arrivalList->property("contentWidth").toReal() <= arrivalList->width()
                       && !horizontalScrollBar->isVisible() && !scrollLeft->isVisible() && !scrollRight->isVisible();
            },
            2000))
    {
        qCritical() << "Arrival scrollbar remained visible after widening:"
                    << "content width" << arrivalList->property("contentWidth") << "viewport width"
                    << arrivalList->width() << "scrollbar visible" << horizontalScrollBar->isVisible();
        return 33;
    }

    return 0;
}

int main(int argc, char* argv[])
{
    const int result = runBootstrapTests(argc, argv);
    if (result != 0)
    {
        qCritical() << "qmlBootstrapTests failed with code" << result;
    }
    return result;
}

#include "qmlBootstrapTests.moc"
