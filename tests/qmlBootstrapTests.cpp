#include <QColor>
#include <QDebug>
#include <QGuiApplication>
#include <QImageReader>
#include <QMetaObject>
#include <QMatrix4x4>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QJSValue>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QSurfaceFormat>
#include <QTranslator>
#include <QVariantList>
#include <QVariantMap>
#include <QUrl>
#include <QtCore/qtestsupport_core.h>
#include <qqml.h>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <functional>
#include <limits>

#include "MapViewModel.h"
#ifdef HMIIOS_ENABLE_3D_TERRAIN
#include "TerrainGeometry.h"
#include "AircraftGeometry.h"
#include "TerrainFlightTrailGeometry.h"
#include "TerrainRoadGeometry.h"
#include "geoTransform.h"
#include "liveMarkerLabels.h"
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

public:
    QVariantMap values() const
    {
        return m_values;
    }

    Q_INVOKABLE bool setValue(const QString& group, const QString& name, const QString& value)
    {
        const QString key = group + QLatin1Char('.') + name;
        if (!m_values.contains(key))
        {
            return false;
        }
        m_values.insert(key, value);
        emit valuesChanged();
        return true;
    }

signals:
    void valuesChanged();

private:
    QVariantMap m_values{
        {QStringLiteral("app.language"), QStringLiteral("en")},
        {QStringLiteral("app.theme"), QStringLiteral("dark")},
        {QStringLiteral("display.vsync"), QStringLiteral("true")},
    };
};

class TestBusService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList arrivals READ arrivals NOTIFY stateChanged)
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
private:
    QVariantList m_arrivals;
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
    Q_PROPERTY(QVariant terrainRoadSources READ terrainRoadSources CONSTANT)
#endif

public:
#ifdef HMIIOS_ENABLE_3D_TERRAIN
    TestController()
    {
        auto roads = std::make_shared<LayerGeometry>();
        roads->vertices = {{-12000,5000,0}, {12000,5000,0}};
        roads->rings = {0, 2};
        roads->renderType = {3};
        const auto empty = std::make_shared<const LayerGeometry>();
        m_roadSources = {roads, empty, empty, roads};
    }
    QVariant terrainRoadSources() const { return QVariant::fromValue(m_roadSources); }
    Q_INVOKABLE QString terrainFlightLabel(const QString& callsign, int altitudeFeet) const
    {
        return flightMarkerLabel(callsign, altitudeFeet);
    }
    Q_INVOKABLE QString terrainBusLabel(const QString& service, const QString& queue, const QVariantMap& bus) const
    {
        return busMarkerLabel(service, queue, bus.value(QStringLiteral("estimatedArrival")).toString(),
                              bus.value(QStringLiteral("load")).toString(), bus.value(QStringLiteral("type")).toString());
    }
    Q_INVOKABLE QColor terrainLayerColor(int index) const
    {
        if (index == 12) return QColor::fromRgbF(0.7, 0.7, 0.7, 0.5);
        if (index == 14) return QColor::fromRgbF(0.9, 0.9, 0.1, 0.3);
        if (index == 20) return QColor::fromRgbF(0.0, 1.0, 0.0, 0.6);
        if (index == 26) return QColor::fromRgbF(1.0, 0.65, 0.0, 0.92);
        if (index == 28) return QColor::fromRgbF(1.0, 0.65, 0.0, 0.5);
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
        auto coast = polygons({{{-16000,-12000,0},{16000,-12000,0},{16000,12000,0},{-16000,12000,0}},
                      {{-8000,-4000,0},{-6000,-4000,0},{-6000,-2000,0},{-8000,-2000,0}},
                      {{17000,1000,0},{17250,1000,0},{17250,1250,0},{17000,1250,0}}});
        coast->property.centerX = 103.84810f;
        coast->property.centerY = WGS84_TO_WGS84WEBMERCATOR(1.35059);
        return QVariant::fromValue(TerrainContours{coast,
            polygons({}),
            polygons({{{-1000,-1000,0},{1000,-1000,0},{1000,1000,0},{-1000,1000,0}}})});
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
    void settingsChanged();

private:
#ifdef HMIIOS_ENABLE_3D_TERRAIN
    TerrainRoadSources m_roadSources;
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
        const float halfWidth = scene->property("width").toFloat() / camera->property("horizontalMagnification").toFloat() / 2;
        const float halfHeight = scene->property("height").toFloat() / camera->property("verticalMagnification").toFloat() / 2;
        projection.ortho(-halfWidth, halfWidth, -halfHeight, halfHeight,
                         camera->property("clipNear").toFloat(), camera->property("clipFar").toFloat());
    }
    if (!invertible)
        return false;
    for (const auto* surface : {static_cast<const QQuick3DGeometry*>(&geometry),
                               static_cast<const QQuick3DGeometry*>(geometry.seaGeometry()),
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
                    if (!(clip.w() > 0) || !std::isfinite(clip.x()) || !std::isfinite(clip.y()) || !std::isfinite(clip.z())
                        || std::abs(clip.x() / clip.w()) > 1 || std::abs(clip.y() / clip.w()) > 1
                        || std::abs(clip.z() / clip.w()) > 1)
                        return false;
                    QVariant projected;
                    if (!QMetaObject::invokeMethod(preview, "projectPoint", Q_RETURN_ARG(QVariant, projected),
                                                    Q_ARG(QVariant, QVariant::fromValue(QVector3D(x, y, z)))))
                        return false;
                    const auto screen = projected.value<QVector3D>();
                    if (screen.x() < 0 || screen.x() > scene->property("width").toFloat()
                        || screen.y() < 0 || screen.y() > scene->property("height").toFloat())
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

static bool testTerrainWater(QQuickWindow& window, QQuickItem* preview,
                             const std::function<QImage()>& capture)
{
    auto* animation = preview->findChild<QObject*>(QStringLiteral("waterAnimation"));
    if (!animation || !animation->setProperty("running", false))
        return false;
    const auto frame = [&](double time, double seaOpacity, double inlandOpacity) {
        preview->setProperty("waterTime", time);
        preview->setProperty("seaOpacity", seaOpacity);
        preview->setProperty("inlandWaterOpacity", inlandOpacity);
        QTest::qWait(60);
        return capture();
    };
    const auto difference = [](QRgb a, QRgb b) {
        return std::abs(qRed(a) - qRed(b)) + std::abs(qGreen(a) - qGreen(b))
             + std::abs(qBlue(a) - qBlue(b));
    };
    const QImage empty = frame(0, 0, 0);
    const QImage opaque = frame(0, 1, 0);
    const QImage half = frame(0, 0.5, 0);
    const QImage still = frame(0, 1, 0);
    const QImage moved = frame(30, 1, 0);
    const QImage beforeLoop = frame(119.99, 1, 0);
    const QImage looped = frame(120, 1, 0);
    const QImage inland = frame(0, 0, 1);
    const QImage inlandHalf = frame(0, 0, 0.5);
    if (empty.isNull() || opaque.size() != empty.size() || half.size() != empty.size()
        || still.size() != empty.size() || moved.size() != empty.size()
        || beforeLoop.size() != empty.size() || looped.size() != empty.size()
        || inland.size() != empty.size() || inlandHalf.size() != empty.size())
        return false;
    int seaPixels = 0, animatedPixels = 0, blendedPixels = 0, inlandPixels = 0, inlandBlended = 0;
    qint64 stableError = 0, loopError = 0, seamError = 0;
    for (int y = 0; y < empty.height(); ++y)
        for (int x = 0; x < empty.width(); ++x)
        {
            const QRgb background = empty.pixel(x, y);
            const QRgb full = opaque.pixel(x, y);
            const int delta = difference(background, full);
            if (delta > 12)
            {
                ++seaPixels;
                animatedPixels += difference(full, moved.pixel(x, y)) > 5;
                const int fromBackground = difference(background, half.pixel(x, y));
                const int fromFull = difference(full, half.pixel(x, y));
                blendedPixels += fromBackground > 2 && fromFull > 2
                    && fromBackground < delta && fromFull < delta;
                stableError += difference(full, still.pixel(x, y));
                loopError += difference(full, looped.pixel(x, y));
                seamError += difference(full, beforeLoop.pixel(x, y));
            }
            const int inlandDelta = difference(background, inland.pixel(x, y));
            if (inlandDelta > 12)
            {
                ++inlandPixels;
                const int fromBackground = difference(background, inlandHalf.pixel(x, y));
                const int fromFull = difference(inland.pixel(x, y), inlandHalf.pixel(x, y));
                inlandBlended += fromBackground > 2 && fromFull > 2
                    && fromBackground < inlandDelta && fromFull < inlandDelta;
            }
        }
    if (seaPixels < 200 || animatedPixels < seaPixels / 8 || blendedPixels < seaPixels / 2
        || inlandPixels < 10 || inlandBlended < inlandPixels / 2
        || stableError > seaPixels || loopError > seaPixels * 2 || seamError > seaPixels * 2)
    {
        qCritical() << "3D water pixels must render, animate, loop smoothly and blend:"
                    << seaPixels << animatedPixels << blendedPixels << inlandPixels << inlandBlended
                    << stableError << loopError << seamError;
        return false;
    }

    frame(0, 1, 0);
    if (!QMetaObject::invokeMethod(preview, "panBy", Q_ARG(QVariant, QVariant(8)),
                                   Q_ARG(QVariant, QVariant(0))))
        return false;
    QTest::qWait(100);
    const QImage panned = capture();
    qint64 anchoredError = 0, screenError = 0;
    int compared = 0;
    for (int y = 1; y < empty.height() - 1; ++y)
        for (int x = 9; x < empty.width() - 9; ++x)
        {
            if (difference(empty.pixel(x, y), opaque.pixel(x, y)) <= 12
                || difference(empty.pixel(x - 8, y), opaque.pixel(x - 8, y)) <= 12
                || difference(empty.pixel(x - 1, y), opaque.pixel(x - 1, y)) <= 12
                || difference(empty.pixel(x + 1, y), opaque.pixel(x + 1, y)) <= 12
                || difference(empty.pixel(x, y - 1), opaque.pixel(x, y - 1)) <= 12
                || difference(empty.pixel(x, y + 1), opaque.pixel(x, y + 1)) <= 12)
                continue;
            anchoredError += difference(opaque.pixel(x, y), panned.pixel(x + 8, y));
            screenError += difference(opaque.pixel(x, y), panned.pixel(x, y));
            ++compared;
        }
    QMetaObject::invokeMethod(preview, "resetCamera");
    preview->setProperty("seaOpacity", 0.92);
    preview->setProperty("inlandWaterOpacity", 0.78);
    animation->setProperty("running", true);
    QTest::qWait(150);
    const QImage automaticStart = capture();
    QTest::qWait(1000);
    const QImage automaticEnd = capture();
    if (compared < 100 || anchoredError >= screenError / 2)
    {
        qCritical() << "Water pattern must stay attached to the world when panning:"
                    << compared << anchoredError << screenError;
        return false;
    }
    int automaticChanges = 0;
    for (int y = 0; y < empty.height(); ++y)
        for (int x = 0; x < empty.width(); ++x)
            if (difference(empty.pixel(x, y), opaque.pixel(x, y)) > 12)
                automaticChanges += difference(automaticStart.pixel(x, y), automaticEnd.pixel(x, y)) > 2;
    if (automaticChanges < std::max(10, seaPixels / 200))
    {
        qCritical() << "The running water animation must visibly change sea pixels:" << automaticChanges << seaPixels;
        return false;
    }
    return true;
}

static bool testTerrainRoads(QQuickItem* preview, MapViewModel& map,
                             const std::function<QImage()>& capture)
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
    preview->setProperty("waterTime", 0);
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

static QQuickItem* terrainLabel(QQuickItem* parent, const QString& name)
{
    if (parent->objectName() == name)
        return parent;
    for (auto* child : parent->childItems())
        if (auto* label = terrainLabel(child, name))
            return label;
    return nullptr;
}

static bool testTerrainLabelProjection(QQuickItem* preview, QQuickItem* label,
                                       const std::function<QImage()>& capture)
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
        return (actual - expected).length() < 0.75f
            && std::abs(label->x() - expected.x() - 10) < 0.75
            && std::abs(label->y() - expected.y() - label->property("verticalOffset").toDouble()) < 0.75
            && QQmlProperty(label, QStringLiteral("font.pixelSize")).read().toInt() == 12;
    };
    const auto check = [&] {
        QTest::qWait(100);
        capture();
        if (!QTest::qWaitFor(matchesProjection, 3000) || !label->isVisible())
        {
            qCritical() << "Terrain labels must follow the camera's actual projection"
                        << label->objectName() << label->property("screenPosition");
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
    for (const auto& change : {
            std::pair{"cameraYaw", QVariant(originalYaw.toDouble() + 30)},
            std::pair{"cameraPitch", QVariant(originalPitch.toDouble() + 15)},
            std::pair{"zoomScale", QVariant(originalZoom.toDouble() * 0.8)},
            std::pair{"perspective", QVariant(!originalPerspective.toBool())}})
    {
        preview->setProperty(change.first, change.second);
        if (!check())
            return false;
        if ((label->property("screenPosition").value<QVector3D>() - previous).length() < 0.1f)
        {
            qCritical() << "Camera changes must move an off-centre label" << label->objectName()
                        << change.first << previous << label->property("screenPosition");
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
    const auto mouse = [&](QEvent::Type type, const QPointF& point, Qt::MouseButton button,
                           Qt::MouseButtons buttons) {
        QMouseEvent event(type, point, preview->window()->mapToGlobal(point.toPoint()),
                          button, buttons, Qt::NoModifier);
        QCoreApplication::sendEvent(preview->window(), &event);
    };
    mouse(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, start + QPointF(20, 10), Qt::NoButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, start + QPointF(20, 10), Qt::LeftButton, Qt::NoButton);
    if ((preview->property("panOffset").value<QVector3D>() - originalPan.value<QVector3D>()).length() < 0.1f
        || preview->property("cameraYaw") != originalYaw || preview->property("cameraPitch") != originalPitch)
    {
        qCritical() << "Dragging over a terrain label must still pan the map" << label->objectName();
        return false;
    }
    preview->setProperty("panOffset", originalPan);
    if (!check())
        return false;
    auto* camera = preview->findChild<QObject*>(originalPerspective.toBool()
        ? QStringLiteral("terrainPerspectiveCamera") : QStringLiteral("terrainOrthographicCamera"));
    const auto direction = camera->property("scenePosition").value<QVector3D>()
        - preview->property("cameraTarget").value<QVector3D>();
    preview->setProperty("panOffset", QVariant::fromValue(originalPan.value<QVector3D>() - direction * 2));
    QTest::qWait(100);
    capture();
    if (!QTest::qWaitFor([&] { return !label->isVisible(); }, 3000))
    {
        qCritical() << "Terrain labels behind the camera must be hidden";
        return false;
    }
    preview->setProperty("panOffset", QVariant::fromValue(originalPan.value<QVector3D>()
        + QVector3D(halfHeight * 8, 0, 0)));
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
    const auto hit = terrain->pickRay({sample.x(), 100000, sample.z()}, {0,-1,0}, 200000);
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
    second[QStringLiteral("estimatedArrival")] = QDateTime::currentDateTime().addSecs(8 * 60 + 30).toString(Qt::ISODate);
    second[QStringLiteral("load")] = QStringLiteral("LSD");
    second[QStringLiteral("type")] = QStringLiteral("DD");
    third[QStringLiteral("estimatedArrival")] = QStringLiteral("2000-01-01T00:00:00Z");
    second[QStringLiteral("longitude")] = vehicle.value(QStringLiteral("longitude")).toDouble() + 0.001;
    third[QStringLiteral("longitude")] = vehicle.value(QStringLiteral("longitude")).toDouble() - 0.001;
    QVariantMap service{{QStringLiteral("serviceNo"), QStringLiteral("10")},
                        {QStringLiteral("nextBus"), vehicle},
                        {QStringLiteral("nextBus2"), second},
                        {QStringLiteral("nextBus3"), third}};
    const QVariantMap missingBus{{QStringLiteral("latitude"), 0}, {QStringLiteral("longitude"), 0},
                                {QStringLiteral("estimatedArrival"), QString()}};
    const QVariantMap unavailable{{QStringLiteral("serviceNo"), QStringLiteral("20")},
                                 {QStringLiteral("nextBus"), missingBus},
                                 {QStringLiteral("nextBus2"), missingBus},
                                 {QStringLiteral("nextBus3"), missingBus}};
    map.setDisplayLayer(busMask, false);
    map.setDisplayLayer(labelMask, false);
    map.setDisplayLayer(1ULL << 6, true);
    buses.setArrivals({service, unavailable});
    QTest::qWait(150);
    const QImage withoutBus = capture();
    if (preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus")))
    {
        qCritical() << "A low display-mask bit must not enable the 64-bit Bus Tracks layer";
        return false;
    }
    map.setDisplayLayer(busMask, true);
    if (!QTest::qWaitFor([&] {
            return preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus"))
                && preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus2"))
                && preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus3"));
        }, 3000))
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
        || terrain->groundPosition(std::numeric_limits<double>::quiet_NaN(), 0).value(QStringLiteral("visible")).toBool())
    {
        qCritical() << "Bus models must sit on the retained terrain and omit unavailable coordinates" << position << ground;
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
    if (!QTest::qWaitFor([&] {
            auto* label = terrainLabel(preview, QStringLiteral("terrainBusLabel_10_nextBus"));
            auto* secondLabel = terrainLabel(preview, QStringLiteral("terrainBusLabel_10_nextBus2"));
            auto* thirdLabel = terrainLabel(preview, QStringLiteral("terrainBusLabel_10_nextBus3"));
            return label && label->isVisible()
                && label->property("text").toString() == QStringLiteral("Svc 10 (Next)\nArr [SEA,SD]")
                && secondLabel && secondLabel->property("text").toString() == QStringLiteral("Svc 10 (2nd)\n8m [LSD,DD]")
                && thirdLabel && thirdLabel->property("text").toString() == QStringLiteral("Svc 10 (3rd)\n0m [SEA,SD]")
                && !terrainLabel(preview, QStringLiteral("terrainBusLabel_20_nextBus"));
        }, 3000))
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
    if (!QTest::qWaitFor([&] {
            return !preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus")) && label->isVisible();
        }, 3000))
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
    if (!QTest::qWaitFor([&] {
            auto* updated = preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus"));
            auto* updatedLabel = terrainLabel(preview, QStringLiteral("terrainBusLabel_10_nextBus"));
            return updated && updated->property("visible").toBool()
                && updated->property("position").value<QVector3D>().x() > position.x() + 90
                && std::abs(updated->property("eulerRotation").value<QVector3D>().y() + 90) < 0.01
                && !preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus2"))
                && !preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus3"))
                && updatedLabel && updatedLabel->property("text").toString() == QStringLiteral("Svc 10 (Next)\nArr [SDA,DD]")
                && updatedLabel->property("worldPosition").value<QVector3D>().x() > position.x() + 90
                && !terrainLabel(preview, QStringLiteral("terrainBusLabel_10_nextBus2"))
                && !terrainLabel(preview, QStringLiteral("terrainBusLabel_10_nextBus3"));
        }, 3000))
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
    if (!QTest::qWaitFor([&] {
            auto* updated = preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus"));
            auto* updatedLabel = terrainLabel(preview, QStringLiteral("terrainBusLabel_10_nextBus"));
            return updated && !updated->property("visible").toBool()
                && updatedLabel && !updatedLabel->property("visible").toBool();
        }, 3000))
        return false;
    buses.setArrivals({});
    map.setDisplayLayer(busMask, false);
    if (!QTest::qWaitFor([&] { return !preview->findChild<QObject*>(QStringLiteral("terrainBus_10_nextBus")); }, 3000)
        || terrainLabel(preview, QStringLiteral("terrainBusLabel_10_nextBus"))
        || terrain->mesh() != originalMesh)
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
    const auto ground = terrain->pickRay(QVector3D(lowPosition.x(), 100000, lowPosition.z()),
                                         QVector3D(0, -1, 0), 200000);
    if (!lowFlight.value(QStringLiteral("visible")).toBool()
        || !ground.value(QStringLiteral("hit")).toBool()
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
        history.append(QVariantMap{{QStringLiteral("latitude"), aircraft.value(QStringLiteral("latitude"))},
                                   {QStringLiteral("longitude"), aircraft.value(QStringLiteral("longitude")).toDouble()
                                                                    - (3 - i) * 0.04},
                                   {QStringLiteral("altitude"), 6000 + i * 1000}});
    aircraft.insert(QStringLiteral("history"), history);
    const auto aircraftPosition = terrain->flightPosition(aircraft.value(QStringLiteral("latitude")).toDouble(),
        aircraft.value(QStringLiteral("longitude")).toDouble(), aircraft.value(QStringLiteral("altitude")).toDouble())
        .value(QStringLiteral("position")).value<QVector3D>();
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
            qCritical() << "Aircraft dimensions must be one twelfth of their original size"
                        << zoom << modelScale << expectedScale;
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
            if (std::abs(span - (station == 0 ? 3.8f : 14.0f)) < 0.001f
                && vertex[2] > -26 && vertex[2] < 26)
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
            if (chord <= 0 || chord > (station == 0 ? 20.0f : 18.0f) + 0.001f
                || thickness <= 0 || thickness > (station == 0 ? 1.1f : 0.9f) + 0.001f)
            {
                qCritical() << "Both wing roots must have a narrower chord and thinner profile"
                            << side << station << chord << thickness;
                return false;
            }
        }
        if (innerLeading[side] >= outerLeading[side] || outerLeading[side] == 100)
        {
            qCritical() << "Both wings must sweep aft toward their tips" << side
                        << innerLeading[side] << outerLeading[side];
            return false;
        }
    }
    const QVector3D previous = flight->property("position").value<QVector3D>();
    aircraft[QStringLiteral("heading")] = 90;
    flights.setAircraft({aircraft});
    if (!QTest::qWaitFor([&] {
            auto* updated = preview->findChild<QObject*>(QStringLiteral("terrainFlight_test"));
            return updated && std::abs(updated->property("eulerRotation").value<QVector3D>().y() + 90) < 0.01;
        }, 3000))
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
        qCritical() << "Changing aircraft heading must leave a visible rotated model"
                    << rotatedPixels << visibleAfterUpdate;
        return false;
    }
    map.setDisplayLayer(labelMask, true);
    if (!QTest::qWaitFor([&] {
            auto* label = terrainLabel(preview, QStringLiteral("terrainFlightLabel_test"));
            return label && label->isVisible() && label->property("text").toString() == QStringLiteral("SQ123\n9000");
        }, 3000))
    {
        auto* failedLabel = terrainLabel(preview, QStringLiteral("terrainFlightLabel_test"));
        qCritical() << "Flight labels must show the 2D callsign and barometric altitude"
                    << failedLabel << (failedLabel ? failedLabel->property("text") : QVariant())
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
    if (!QTest::qWaitFor([&] {
            return label->isVisible() && !preview->findChild<QObject*>(QStringLiteral("terrainFlight_test"));
        }, 3000))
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
        qCritical() << "Flight trails must render recorded altitudes and fade towards the oldest sample"
                    << trailPixels << firstAlpha << lastAlpha << firstHeight << lastHeight;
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
    if (!QTest::qWaitFor([&] {
            auto* updated = preview->findChild<QObject*>(QStringLiteral("terrainFlight_test"));
            auto* updatedLabel = terrainLabel(preview, QStringLiteral("terrainFlightLabel_test"));
            return updated && updated->property("position").value<QVector3D>().x() > previous.x() + 500
                && updatedLabel && updatedLabel->property("text").toString() == QStringLiteral("SQ456\n9001")
                && updatedLabel->property("worldPosition").value<QVector3D>().x() > previous.x() + 500;
        }, 3000) || flightPixels < 5 || previous.y() < 914)
    {
        qCritical() << "Live flight markers must render at altitude and follow updates" << flightPixels << previous;
        return false;
    }
    aircraft[QStringLiteral("longitude")] = 0.0;
    flights.setAircraft({aircraft});
    if (!QTest::qWaitFor([&] {
            auto* updated = preview->findChild<QObject*>(QStringLiteral("terrainFlight_test"));
            auto* updatedLabel = terrainLabel(preview, QStringLiteral("terrainFlightLabel_test"));
            return updated && !updated->property("visible").toBool()
                && updatedLabel && !updatedLabel->property("visible").toBool();
        }, 3000))
    {
        qCritical() << "Aircraft outside terrain coverage must not be shown";
        return false;
    }
    flights.setAircraft({});
    if (!QTest::qWaitFor([&] {
            return !preview->findChild<QObject*>(QStringLiteral("terrainFlight_test"))
                && !terrainLabel(preview, QStringLiteral("terrainFlightLabel_test"));
        }, 3000))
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
    for (const auto& orientation : {std::pair{0.0, 90.0}, std::pair{90.0, 40.0},
                                    std::pair{180.0, 270.0}, std::pair{270.0, 40.0},
                                    std::pair{395.0, 40.0}, std::pair{-30.0, 290.0}})
    {
        preview->setProperty("cameraYaw", orientation.first);
        preview->setProperty("cameraPitch", orientation.second);
        QTest::qWait(80);
        const auto image = capture();
        auto* camera = preview->findChild<QObject*>(preview->property("perspective").toBool()
            ? QStringLiteral("terrainPerspectiveCamera") : QStringLiteral("terrainOrthographicCamera"));
        const auto expected = camera->property("sceneTransform").value<QMatrix4x4>().inverted()
            .mapVector(QVector3D(0, 0, -1)).normalized();
        const auto actual = compass->property("northDirection").value<QVector3D>();
        const int bearing = qRound(std::fmod(std::fmod(orientation.first, 360.0) + 360.0, 360.0)) % 360;
        if ((expected - actual).length() > 0.001f
            || heading->property("text").toString() != QStringLiteral("%1\u00b0").arg(bearing)
            || redPixels(image) < 20)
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
    const auto mouse = [&](QEvent::Type type, const QPointF& point, Qt::MouseButton button,
                           Qt::MouseButtons buttons) {
        QMouseEvent event(type, point, preview->window()->mapToGlobal(point.toPoint()),
                          button, buttons, Qt::NoModifier);
        QCoreApplication::sendEvent(preview->window(), &event);
    };
    mouse(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, start + QPointF(20, 10), Qt::NoButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, start + QPointF(20, 10), Qt::LeftButton, Qt::NoButton);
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
        const auto expected = geometry.pickRay({5000,10000,-5000}, {0,-1,0}, 20000);
        const auto world = expected.value(QStringLiteral("worldPosition")).value<QVector3D>();
        const auto screen = project(world);
        QVariant picked;
        if (!expected.value(QStringLiteral("hit")).toBool() || screen.z() < 0
            || !QMetaObject::invokeMethod(preview, "pickAt", Q_RETURN_ARG(QVariant, picked),
                                          Q_ARG(QVariant, QVariant(screen.x())), Q_ARG(QVariant, QVariant(screen.y()))))
            return false;
        const auto result = picked.metaType() == QMetaType::fromType<QJSValue>()
            ? picked.value<QJSValue>().toVariant().toMap() : picked.toMap();
        const auto position = result.value(QStringLiteral("worldPosition")).value<QVector3D>();
        const auto map = result.value(QStringLiteral("mapPosition")).toPointF();
        if (!result.value(QStringLiteral("hit")).toBool() || (position - world).length() > 0.2
            || std::abs(X_WGS84_BUILD_COORD_TO_MAP_COORD(result.value(QStringLiteral("longitude")).toDouble(), mapProperty)
                        - map.x()) > 0.01
            || std::abs(Y_WGS84_BUILD_COORD_TO_MAP_COORD(result.value(QStringLiteral("latitude")).toDouble(), mapProperty)
                        - map.y()) > 0.01 || controller.statusMessage().isEmpty())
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
        if (preview->property("cameraPitch").toDouble() != 180
            || preview->property("cameraYaw").toDouble() != 15)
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
        if (preview->property("cameraPitch").toDouble() != 290
            || std::abs(belowAfter.x() - belowBefore.x() - 30) > 0.5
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
                || std::abs(preview->property("cameraDistance").toDouble() - expectedDistance) > expectedDistance * 1e-6)
            {
                qCritical() << "Zoom and orbit distance must continue beyond the former limits"
                            << steps << actualZoom << expectedZoom;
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
    const auto lake = geometry.pickRay({0,10000,0}, {0,-1,0}, 20000);
    const auto sea = geometry.pickRay({-7000,10000,3000}, {0,-1,0}, 20000);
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
    const QPointF start = canvas->mapToScene(QPointF(canvas->width()/2, canvas->height()/2));
    const auto mouse = [&](QEvent::Type type, const QPointF& point, Qt::MouseButton button,
                           Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        QMouseEvent event(type, point, window.mapToGlobal(point.toPoint()), button, buttons, modifiers);
        QCoreApplication::sendEvent(&window, &event);
    };
    mouse(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, start + QPointF(40,20), Qt::NoButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, start + QPointF(40,20), Qt::LeftButton, Qt::NoButton);
    if (preview->property("panOffset").value<QVector3D>().length() == 0
        || preview->property("cameraYaw").toDouble() != 35 || preview->property("cameraPitch").toDouble() != 40)
    {
        qCritical() << "Plain left drag must pan without orbiting";
        return false;
    }
    QMetaObject::invokeMethod(preview, "resetCamera");
    mouse(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton, Qt::ShiftModifier);
    mouse(QEvent::MouseMove, start + QPointF(40,20), Qt::NoButton, Qt::LeftButton, Qt::ShiftModifier);
    mouse(QEvent::MouseButtonRelease, start + QPointF(40,20), Qt::LeftButton, Qt::NoButton, Qt::ShiftModifier);
    if (preview->property("cameraYaw").toDouble() != 49 || preview->property("cameraPitch").toDouble() != 45
        || preview->property("panOffset").value<QVector3D>().length() != 0)
    {
        qCritical() << "Shift-left drag must orbit without panning" << preview->size() << start;
        return false;
    }
    QWheelEvent wheel(start, window.mapToGlobal(start.toPoint()), {}, {0,120}, Qt::NoButton,
                      Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(&window, &wheel);
    if (preview->property("zoomScale").toDouble() >= 1)
        return false;
    QKeyEvent reset(QEvent::KeyPress, Qt::Key_R, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &reset);
    if (preview->property("cameraYaw").toDouble() != 35 || preview->property("zoomScale").toDouble() != 1)
        return false;
    mouse(QEvent::MouseButtonPress, start, Qt::RightButton, Qt::RightButton);
    mouse(QEvent::MouseMove, start + QPointF(25,10), Qt::NoButton, Qt::RightButton);
    mouse(QEvent::MouseButtonRelease, start + QPointF(25,10), Qt::RightButton, Qt::NoButton);
    if (preview->property("panOffset").value<QVector3D>().length() == 0
        || preview->property("cameraYaw").toDouble() != 35)
        return false;
    QCoreApplication::sendEvent(&window, &reset);
    QTest::qWait(30);
    window.grabWindow();
    const auto point = geometry.pickRay({5000,10000,-5000}, {0,-1,0}, 20000)
                       .value(QStringLiteral("worldPosition")).value<QVector3D>();
    const auto screen = project(point);
    const auto click = preview->mapToScene(QPointF(screen.x(), screen.y()));
    mouse(QEvent::MouseButtonPress, click, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, click, Qt::LeftButton, Qt::NoButton);
    const auto selected = preview->property("pickedLocation");
    const auto selectedMap = selected.metaType() == QMetaType::fromType<QJSValue>()
        ? selected.value<QJSValue>().toVariant().toMap() : selected.toMap();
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
static int testTerrainMapWater(QQuickWindow& window, QQuickItem* root, QQuickItem* mapViewport,
                               MapViewModel& map, const QString& outputImage)
{
    if (!QTest::qWaitFor([&] { return window.isExposed(); }, 2000)
        || window.rendererInterface()->graphicsApi() != QSGRendererInterface::OpenGL)
    {
        qWarning() << "Skipping terrain water map rendering: no exposed OpenGL window";
        return 77;
    }
    auto* loader = root->findChild<QQuickItem*>(QStringLiteral("terrain3DLoader"));
    auto* button = root->findChild<QQuickItem*>(QStringLiteral("terrain3DToolButton"));
    if (!loader || !button || !QMetaObject::invokeMethod(button, "click")
        || !QTest::qWaitFor([&] { return loader->property("status").toInt() == 1; }, 3000))
        return 70;
    auto* preview = qobject_cast<QQuickItem*>(loader->property("item").value<QObject*>());
    auto* geometry = preview ? preview->findChild<TerrainGeometry*>(QStringLiteral("terrainGeometry")) : nullptr;
    if (!geometry || !QTest::qWaitFor([&] { return !geometry->busy() && geometry->generationCount() == 1; }, 60000)
        || !geometry->hasSea() || !geometry->hasInlandWater())
    {
        qCritical() << "Bundled map terrain and water failed to load";
        return 70;
    }
    const auto capture = [&] {
        const QImage image = window.grabWindow().scaled(window.size());
        const QRectF rectangle(mapViewport->mapToScene(QPointF()), mapViewport->size());
        return image.copy(rectangle.toAlignedRect()).convertToFormat(QImage::Format_RGB32);
    };
    if (!testTerrainCompass(preview, capture))
        return 76;
    if (!testTerrainWater(window, preview, capture))
        return 71;
    if (!testTerrainRoads(preview, map, capture))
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
        auto* road = preview->findChild<TerrainRoadGeometry*>(QStringLiteral("terrainRoadGeometry_") + QLatin1String(layer.first));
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
            .value(QStringLiteral("position")).value<QVector3D>();
        preview->setProperty("panOffset", QVariant::fromValue(focus - geometry->terrainCenter()));
        preview->setProperty("zoomScale", overview ? 0.03 : 0.015);
        preview->setProperty("cameraPitch", overview ? 20 : 65);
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
                if (x >= 2 && y >= 2 && x < harbor.width() - 2 && y < harbor.height() - 2
                    && pixel.red() < 12 && pixel.green() < 12 && pixel.blue() < 12)
                    crackPixels += (isLand(x - 2, y) && isLand(x + 2, y))
                        || (isLand(x, y - 2) && isLand(x, y + 2));
            }
        if (!outputImage.isEmpty() && overview && !harbor.save(outputImage))
        {
            qCritical() << "Cannot save terrain map preview image" << outputImage;
            return 72;
        }
        if (landPixels < 10000 || darkLandPixels * 200 > landPixels || crackPixels * 1000 > landPixels)
        {
            qCritical() << "Terrain must not show dark spikes or cracks" << view << landPixels << darkLandPixels << crackPixels;
            return 72;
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
    if (!root->property("terrain3DSupported").toBool() || !loader || !button || !button->isVisible()
        || loader->property("active").toBool() || !mapViewport->isVisible())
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
        if (!preview || preview->objectName() != QStringLiteral("terrainPreview")
            || mapViewport->isVisible())
        {
            qCritical() << "3D preview must replace, not overlay, the 2D map";
            return 53;
        }
        auto* seaMaterial = preview->findChild<QObject*>(QStringLiteral("navySeaCustomMaterial"));
        auto* inlandMaterial = preview->findChild<QObject*>(QStringLiteral("navyInlandWaterCustomMaterial"));
        if (!seaMaterial || !inlandMaterial
            || !seaMaterial->property("uTime").isValid()
            || !seaMaterial->property("uOpacity").isValid()
            || !inlandMaterial->property("uTime").isValid()
            || !inlandMaterial->property("uOpacity").isValid()
            || seaMaterial->property("uOpacity").toFloat() != 0.92f
            || inlandMaterial->property("uOpacity").toFloat() != 0.78f)
        {
            qCritical() << "3D sea and inland water must expose the navy custom material";
            return 53;
        }
        preview->setProperty("seaOpacity", 0.50);
        preview->setProperty("inlandWaterOpacity", 0.40);
        if (seaMaterial->property("uOpacity").toFloat() != 0.50f
            || inlandMaterial->property("uOpacity").toFloat() != 0.40f)
        {
            qCritical() << "Water opacity must update explicitly";
            return 53;
        }
        preview->setProperty("seaOpacity", 0.92);
        preview->setProperty("inlandWaterOpacity", 0.78);
        const double initialWaterTime = preview->property("waterTime").toDouble();
        QTest::qWait(300);
        if (preview->property("waterTime").toDouble() <= initialWaterTime)
        {
            qCritical() << "Navy water motion must remain continuously animated";
            return 53;
        }
        QTest::qWait(100);
#ifdef HMIIOS_ENABLE_3D_TERRAIN
        auto* geometry = preview->findChild<TerrainGeometry*>(QStringLiteral("terrainGeometry"));
        if (!geometry || !QTest::qWaitFor([&] { return !geometry->busy() && geometry->generationCount() == 1; }, 20000)
            || !geometry->errorString().isEmpty()
            || !geometry->mesh() || geometry->mesh()->vertices().size() < 1000
            || geometry->indexData().size() != qsizetype(geometry->mesh()->indices().size() * 4)
            || geometry->vertexData().size() != qsizetype(geometry->mesh()->vertices().size() * 32)
            || !geometry->hasSea()
            || geometry->stride() != 32 || geometry->attributeCount() != 4
            || geometry->attribute(3).semantic != QQuick3DGeometry::Attribute::IndexSemantic
            || geometry->attribute(3).componentType != QQuick3DGeometry::Attribute::U32Type
            || geometry->boundsMin() != geometry->mesh()->boundsMinimum()
            || geometry->boundsMax() != geometry->mesh()->boundsMaximum())
        {
            qCritical() << "The preview must use the generated indexed terrain and its actual bounds";
            return 60;
        }
        window.grabWindow();
        if (!terrainFitsCamera(preview, *geometry))
        {
            qCritical() << "The actual rendered projection must frame all terrain surfaces";
            return 60;
        }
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
        const auto connection = QObject::connect(geometry, &QQuick3DGeometry::geometryChanged,
                                                preview, [&] { ++geometryChanges; });
#endif
        int greenPixels = 0;
        int navyPixels = 0;
        int inlandWaterPixels = 0;
        for (int y = 0; y < scene.height(); ++y)
            for (int x = 0; x < scene.width(); ++x)
            {
                const QColor pixel = scene.pixelColor(x, y);
                greenPixels += pixel.green() > 35 && pixel.green() > pixel.red() * 1.5
                    && pixel.green() > pixel.blue() * 1.25;
                navyPixels += pixel.red() < 15 && pixel.green() < 30 && pixel.blue() > 30;
                inlandWaterPixels += pixel.green() > 30 && pixel.blue() > pixel.green() * 1.3
                    && pixel.green() > pixel.red() * 2;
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
        if (iteration == 0 && !testTerrainWater(window, preview, capture))
            return 69;
        if (iteration == 0 && (!mapState || !testTerrainRoads(preview, *mapState, capture)))
            return 73;
        auto* flights = qobject_cast<TestFlightService*>(root->property("flights").value<QObject*>());
        if (iteration == 0 && (!mapState || !flights || !testTerrainRailwaysAndFlights(preview, *mapState, *flights, capture)))
            return 74;
        auto* buses = qobject_cast<TestBusService*>(root->property("buses").value<QObject*>());
        if (iteration == 0 && (!mapState || !buses || !testTerrainBuses(preview, *mapState, *buses, capture)))
            return 75;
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
            if (!QTest::qWaitFor([&] { return preview->size() == loader->size()
                                            && loader->width() == mapViewport->width(); }, 2000))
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
            || geometry->vertexData() == vertices
            || geometry->mesh() == snapshot)
        {
            qCritical() << "Changed terrain inputs must replace geometry while retaining the previous immutable snapshot";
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
            expectedParameters.seed = 45;
            const auto expected = CoastalTerrain(expectedParameters,
                controller.terrainContours().value<TerrainContours>()).generateMeshes();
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
            geometry->setSeed(43); // Unload while generation is still pending.
#endif
        if (!QMetaObject::invokeMethod(button, "click")
            || !QTest::qWaitFor([&] { return !loader->property("item").value<QObject*>()
                                            && mapViewport->isVisible(); }, 2000)
            || capture() != baseline)
        {
            qCritical() << "Switching back must unload 3D and preserve the 2D viewport";
            return 58;
        }
        if (!inactiveMap || inactiveMap->navigationEvents != initialMapEvents
            || !mapState || mapState->displayMask() != initialMask)
        {
            qCritical() << "3D navigation must not deliver input to or change the hidden 2D map";
            return 68;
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
    )", QUrl());
    std::unique_ptr<QObject> startupObject(invalidStartup.create());
    auto* startupGeometry = qobject_cast<TerrainGeometry*>(startupObject.get());
    if (!startupGeometry || startupGeometry->busy() || startupGeometry->generationCount() != 0
        || startupGeometry->errorString().isEmpty())
    {
        qCritical() << "Invalid initial parameters must not launch an older valid generation";
        return 66;
    }
    startupGeometry->setGridResolution(129);
    if (!QTest::qWaitFor([&] { return !startupGeometry->busy() && startupGeometry->generationCount() == 1; }, 20000)
        || !startupGeometry->errorString().isEmpty())
    {
        qCritical() << "Correcting rejected input back to the previous value must recover generation";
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
    auto* invalidGeometry = invalidPreview ? invalidPreview->findChild<TerrainGeometry*>(QStringLiteral("terrainGeometry")) : nullptr;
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
    const bool terrainTest = arguments.contains(QStringLiteral("--terrain-preview"));
    const bool terrainMapTest = arguments.contains(QStringLiteral("--terrain-map-water"));
#ifndef HMIIOS_TERRAIN_MAP_TEST
    if (terrainMapTest)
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
            || arguments[outputArgument + 1].isEmpty()
            || arguments[outputArgument + 1].startsWith(QLatin1String("--")))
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
    if (terrainMapTest && !controller.loadTerrainMap())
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
    qmlRegisterType<AircraftGeometry>("HMIIOS.Terrain", 1, 0, "AircraftGeometry");
    qmlRegisterType<TerrainRoadGeometry>("HMIIOS.Terrain", 1, 0, "TerrainRoadGeometry");
    qmlRegisterType<TerrainFlightTrailGeometry>("HMIIOS.Terrain", 1, 0, "TerrainFlightTrailGeometry");
    engine.rootContext()->setContextProperty(QStringLiteral("terrain3DAvailable"), true);
#else
    engine.rootContext()->setContextProperty(QStringLiteral("terrain3DAvailable"), false);
#endif
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));

    if (engine.rootObjects().size() != 1)
    {
        return 2;
    }

    QObject* root = engine.rootObjects().constFirst();
    if (root->property("configuration").value<QObject*>() != &config ||
        root->property("buses").value<QObject*>() != &buses ||
        root->property("flights").value<QObject*>() != &flights ||
        root->property("map").value<QObject*>() != &map ||
        !root->findChild<QObject*>(QStringLiteral("mapViewport")))
    {
        return 3;
    }
    QObject* themeObject = root->findChild<QObject*>(QStringLiteral("appTheme"));
    QObject* themeMenu = root->findChild<QObject*>(QStringLiteral("themeMenu"));
    QObject* darkThemeMenuItem = root->findChild<QObject*>(QStringLiteral("darkThemeMenuItem"));
    QObject* lightThemeMenuItem = root->findChild<QObject*>(QStringLiteral("lightThemeMenuItem"));
    QObject* highContrastThemeMenuItem = root->findChild<QObject*>(QStringLiteral("highContrastThemeMenuItem"));
    QObject* autoZoomToolButton = root->findChild<QObject*>(QStringLiteral("autoZoomToolButton"));
    if (!themeObject || !themeMenu || !darkThemeMenuItem || !lightThemeMenuItem || !highContrastThemeMenuItem ||
        !autoZoomToolButton || themeMenu->property("title").toString() != QStringLiteral("主题") ||
        darkThemeMenuItem->property("text").toString() != QStringLiteral("深色") ||
        lightThemeMenuItem->property("text").toString() != QStringLiteral("浅色") ||
        highContrastThemeMenuItem->property("text").toString() != QStringLiteral("高对比度") ||
        themeObject->property("currentTheme").toString() != QStringLiteral("dark") ||
        themeObject->property("surfaceColor").value<QColor>() != QColor(QStringLiteral("#202a33")) ||
        QQmlProperty(autoZoomToolButton, QStringLiteral("icon.color")).read().value<QColor>() !=
            QColor(QStringLiteral("#e6edf3")))
    {
        return 24;
    }
    if (!config.setValue(QStringLiteral("app"), QStringLiteral("theme"), QStringLiteral("light")))
    {
        return 25;
    }
    QCoreApplication::processEvents();
    if (themeObject->property("currentTheme").toString() != QStringLiteral("light") ||
        themeObject->property("surfaceColor").value<QColor>() != QColor(QStringLiteral("#f1f3f5")) ||
        QQmlProperty(autoZoomToolButton, QStringLiteral("icon.color")).read().value<QColor>() !=
            QColor(QStringLiteral("#1d2730")) ||
        !lightThemeMenuItem->property("checked").toBool())
    {
        return 26;
    }
    if (!config.setValue(QStringLiteral("app"), QStringLiteral("theme"), QStringLiteral("highContrast")))
    {
        return 27;
    }
    QCoreApplication::processEvents();
    if (themeObject->property("currentTheme").toString() != QStringLiteral("highContrast") ||
        themeObject->property("surfaceColor").value<QColor>() != QColor(Qt::black) ||
        themeObject->property("highlightColor").value<QColor>() != QColor(Qt::yellow) ||
        QQmlProperty(autoZoomToolButton, QStringLiteral("icon.color")).read().value<QColor>() !=
            QColor(Qt::white) ||
        !highContrastThemeMenuItem->property("checked").toBool())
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
    if (!root->findChild<QObject*>(QStringLiteral("customTitleBar")) ||
        !root->findChild<QObject*>(QStringLiteral("minimizeWindowButton")) ||
        !root->findChild<QObject*>(QStringLiteral("maximizeWindowButton")) ||
        !root->findChild<QObject*>(QStringLiteral("closeWindowButton")) ||
        !root->findChild<QObject*>(QStringLiteral("bottomRightResizeHandle")))
    {
        return 20;
    }
    const QStringList iconButtons = {
        QStringLiteral("fullscreenToolButton"), QStringLiteral("normalScreenToolButton"),
        QStringLiteral("centerMapToolButton"), QStringLiteral("mapLayerFilterToolButton"),
        QStringLiteral("selectToolButton"), QStringLiteral("eblToolButton"),
        QStringLiteral("autoZoomToolButton"), QStringLiteral("autoSwingToolButton"),
        QStringLiteral("shaderToysToolButton"),
    };
    for (const QString& name : iconButtons)
    {
        QObject* button = root->findChild<QObject*>(name);
        const QUrl iconSource = button ? QQmlProperty(button, QStringLiteral("icon.source")).read().toUrl() : QUrl();
        if (!button || !button->property("text").toString().isEmpty() || iconSource.isEmpty() ||
            !iconSource.toString().contains(QStringLiteral("/toolbar/")))
        {
            return 22;
        }
    }
    const QStringList toolbarIcons = {
        QStringLiteral("fullscreen.svg"), QStringLiteral("windowed.svg"), QStringLiteral("center-map.svg"),
        QStringLiteral("layer-filter.svg"), QStringLiteral("select.svg"), QStringLiteral("ebl.svg"),
        QStringLiteral("auto-zoom.svg"), QStringLiteral("auto-swing.svg"), QStringLiteral("shader-toys.svg"),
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
    if (!sideToolbar || !mapViewport || !mapViewport->clip() || !mapFilterPanel || !mapFilterPanel->isVisible() ||
        sideToolbar->height() <= sideToolbar->width() ||
        sideToolbar->mapToItem(rootItem, QPointF()).x() >= mapViewport->mapToItem(rootItem, QPointF()).x() ||
        mapFilterPanel->mapToItem(rootItem, QPointF()).x() <= mapViewport->mapToItem(rootItem, QPointF()).x())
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
        || terrainLoader->property("item").value<QObject*>()
        || root->property("terrain3DActive").toBool()
        || terrainButton->isVisible() != root->property("terrain3DSupported").toBool())
    {
        qCritical() << "The default 2D interface must not instantiate a 3D scene";
        return 48;
    }

    rootItem->setHeight(300);
    QCoreApplication::processEvents();
    QQuickItem* filterScrollView = findVisualItem(mapFilterPanel, QStringLiteral("mapFilterScrollView"));
    QQuickItem* filterList = filterScrollView
                                 ? qobject_cast<QQuickItem*>(filterScrollView->property("contentItem").value<QObject*>())
                                 : nullptr;
    QQuickItem* filterScrollBar = findVisualItem(mapFilterPanel, QStringLiteral("mapFilterScrollBar"));
    QQuickItem* filterUp = filterScrollBar
                               ? findVisualItem(filterScrollBar, QStringLiteral("scrollBarDecreaseButton"))
                               : nullptr;
    QQuickItem* filterDown = filterScrollBar
                                 ? findVisualItem(filterScrollBar, QStringLiteral("scrollBarIncreaseButton"))
                                 : nullptr;
    QObject* filterThumb = filterScrollBar ? filterScrollBar->property("contentItem").value<QObject*>() : nullptr;
    QObject* filterTrack = filterScrollBar ? filterScrollBar->property("background").value<QObject*>() : nullptr;
    QQuickItem* landFilter = findVisualItem(mapFilterPanel, QStringLiteral("mapFilterCheckBox_land"));
    if (!filterList || !filterScrollBar || !filterScrollBar->isVisible() || !filterUp || !filterDown ||
        !filterThumb || !filterTrack || !landFilter ||
        filterThumb->property("color").value<QColor>() != themeObject->property("scrollbarThumbColor").value<QColor>() ||
        filterTrack->property("color").value<QColor>().alpha() != 0 ||
        landFilter->width() > filterScrollBar->mapToItem(filterList, QPointF()).x() + 0.5 ||
        filterUp->isEnabled() || !filterDown->isEnabled())
    {
        return 40;
    }
    if (!QMetaObject::invokeMethod(landFilter, "click") ||
        controller.lastDisplayGroup() != QStringLiteral("land") ||
        controller.lastDisplayGroupState() != landFilter->property("checkState").toInt() ||
        !QMetaObject::invokeMethod(filterDown, "clicked"))
    {
        return 41;
    }
    QCoreApplication::processEvents();
    if (filterList->property("contentY").toReal() <= 0 || !filterUp->isEnabled() ||
        !QMetaObject::invokeMethod(filterUp, "clicked"))
    {
        return 42;
    }
    QCoreApplication::processEvents();
    if (filterList->property("contentY").toReal() != 0 ||
        !config.setValue(QStringLiteral("app"), QStringLiteral("theme"), QStringLiteral("light")))
    {
        return 43;
    }
    QCoreApplication::processEvents();
    if (filterThumb->property("color").value<QColor>() != themeObject->property("scrollbarThumbColor").value<QColor>() ||
        !config.setValue(QStringLiteral("app"), QStringLiteral("theme"), QStringLiteral("dark")))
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
    QQuickItem* filterLeft = filterHorizontalBar
                                ? findVisualItem(filterHorizontalBar, QStringLiteral("scrollBarDecreaseButton"))
                                : nullptr;
    QQuickItem* filterRight = filterHorizontalBar
                                 ? findVisualItem(filterHorizontalBar, QStringLiteral("scrollBarIncreaseButton"))
                                 : nullptr;
    const bool wideLayoutReady = QTest::qWaitFor([&] {
        return filterHorizontalBar && filterHorizontalBar->isVisible() && filterScrollBar->isVisible() &&
               filterList->property("contentWidth").toReal() > filterList->width();
    }, 2000);
    if (!wideLayoutReady ||
        !filterLeft || !filterRight || filterLeft->isEnabled() || !filterRight->isEnabled() ||
        filterHorizontalBar->mapToItem(filterScrollBar, QPointF()).x() + filterHorizontalBar->width() > 0.5 ||
        !QMetaObject::invokeMethod(filterRight, "clicked") || filterList->property("contentX").toReal() <= 0 ||
        !QMetaObject::invokeMethod(filterLeft, "clicked") || filterList->property("contentX").toReal() != 0)
    {
        qCritical() << "Map filter horizontal scrolling:"
                    << "horizontal bar" << filterHorizontalBar
                    << "vertical visible" << filterScrollBar->isVisible()
                    << "left" << filterLeft << "right" << filterRight
                    << "content width" << filterList->property("contentWidth")
                    << "viewport width" << filterList->width()
                    << "content x" << filterList->property("contentX");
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
    if (!gfxEffectMenu || !autoZoomMenuItem || !autoSwingMenuItem || !shaderToysMenuItem ||
        gfxEffectMenu->property("title").toString() != QStringLiteral("显示效果"))
    {
        return 17;
    }
    QTranslator englishTranslator;
    if (!englishTranslator.load(QStringLiteral(":/hmiios2014/hmiios2014_en.qm")))
    {
        return 18;
    }
    application.removeTranslator(&translator);
    application.installTranslator(&englishTranslator);
    engine.retranslate();
    if (gfxEffectMenu->property("title").toString() != QStringLiteral("Gfx Effect") ||
        autoZoomMenuItem->property("text").toString() != QStringLiteral("Auto Zoom") ||
        autoSwingMenuItem->property("text").toString() != QStringLiteral("Auto Swing") ||
        shaderToysMenuItem->property("text").toString() != QStringLiteral("Shader Toys"))
    {
        return 19;
    }
    const QColor menuTextColor = QQmlProperty(windowMenu, QStringLiteral("palette.windowText"))
                                     .read().value<QColor>();
    if (menuTextColor.lightness() < 150)
    {
        return 6;
    }

    QObject* configurationMenuItem = root->findChild<QObject*>(QStringLiteral("configurationMenuItem"));
    QObject* configurationDialog = root->findChild<QObject*>(QStringLiteral("configurationDialog"));
    QObject* debugMenu = root->findChild<QObject*>(QStringLiteral("debugMenu"));
    QObject* vsyncMenuItem = root->findChild<QObject*>(QStringLiteral("vsyncMenuItem"));
    if (!vsyncMenuItem || !vsyncMenuItem->property("checked").toBool() ||
        !QMetaObject::invokeMethod(vsyncMenuItem, "click") || controller.vsyncEnabled())
    {
        return 24;
    }
    controller.setVsyncEnabled(true);
    if (!vsyncMenuItem->property("checked").toBool())
    {
        return 25;
    }
    if (!configurationMenuItem || !configurationDialog || !debugMenu ||
        !QMetaObject::invokeMethod(configurationDialog, "open"))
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
    QQuickItem* configurationScrollBar =
        findVisualItem(configurationContent, QStringLiteral("configurationScrollBar"));
    QQuickItem* scrollUpButton = configurationScrollBar
                                    ? findVisualItem(configurationScrollBar, QStringLiteral("scrollBarDecreaseButton"))
                                    : nullptr;
    QQuickItem* scrollDownButton = configurationScrollBar
                                      ? findVisualItem(configurationScrollBar, QStringLiteral("scrollBarIncreaseButton"))
                                      : nullptr;
    QObject* scrollUpGlyph = scrollUpButton ? scrollUpButton->property("contentItem").value<QObject*>() : nullptr;
    QObject* scrollDownGlyph = scrollDownButton ? scrollDownButton->property("contentItem").value<QObject*>() : nullptr;
    QObject* scrollBarTrack = configurationScrollBar
                                  ? configurationScrollBar->property("background").value<QObject*>()
                                  : nullptr;
    if (!scrollUpGlyph || !scrollDownGlyph || !scrollBarTrack ||
        scrollUpGlyph->property("text").toString().isEmpty() ||
        scrollDownGlyph->property("text").toString().isEmpty() ||
        scrollUpGlyph->property("color").value<QColor>().lightness() < 150 ||
        scrollDownGlyph->property("color").value<QColor>().lightness() < 150 ||
        scrollBarTrack->property("color").value<QColor>().alpha() != 0)
    {
        return 16;
    }
    languageConfigField->setProperty("text", QStringLiteral("zh"));
    if (!QMetaObject::invokeMethod(languageConfigField, "editingFinished") ||
        config.values().value(QStringLiteral("app.language")).toString() != QStringLiteral("zh"))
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
    if (!buttonText || !buttonBackground ||
        buttonText->property("color").value<QColor>().lightness() < 150 ||
        buttonBackground->property("color").value<QColor>().lightness() > 150)
    {
        return 10;
    }

    const QStringList arrivalCells = {
        QStringLiteral("arrivalHeaderService"), QStringLiteral("arrivalHeaderFirst"),
        QStringLiteral("arrivalHeaderSecond"), QStringLiteral("arrivalHeaderThird"),
        QStringLiteral("arrivalDataService"), QStringLiteral("arrivalDataFirst"),
        QStringLiteral("arrivalDataSecond"), QStringLiteral("arrivalDataThird"),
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
        if (qAbs(cellItems.at(column)->width() - cellItems.at(column + 4)->width()) > 0.5 ||
            qAbs(cellItems.at(column)->mapToItem(rootItem, QPointF()).x() -
                 cellItems.at(column + 4)->mapToItem(rootItem, QPointF()).x()) > 0.5)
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
    if (!QTest::qWaitFor([&] {
            return arrivalList->width() > initialArrivalWidth &&
                   arrivalList->property("contentWidth").toReal() <= arrivalList->width() &&
                   !horizontalScrollBar->isVisible() && !scrollLeft->isVisible() && !scrollRight->isVisible();
        }, 2000))
    {
        qCritical() << "Arrival table did not fit the wide layout:"
                    << "content width" << arrivalList->property("contentWidth")
                    << "viewport width" << arrivalList->width()
                    << "scrollbar visible" << horizontalScrollBar->isVisible();
        return 31;
    }

    const qreal wideArrivalWidth = arrivalList->width();
    rootItem->setWidth(600);
    if (!QTest::qWaitFor([&] {
            return arrivalList->width() < wideArrivalWidth &&
                   arrivalList->property("contentWidth").toReal() > arrivalList->width() &&
                   horizontalScrollBar->isVisible() && scrollLeft->isVisible() && scrollRight->isVisible();
        }, 2000))
    {
        qCritical() << "Arrival table did not overflow the narrow layout:"
                    << "content width" << arrivalList->property("contentWidth")
                    << "viewport width" << arrivalList->width()
                    << "scrollbar visible" << horizontalScrollBar->isVisible()
                    << "left arrow visible" << scrollLeft->isVisible()
                    << "right arrow visible" << scrollRight->isVisible();
        return 32;
    }

    if (scrollUp->isEnabled() || !scrollDown->isEnabled() || scrollLeft->isEnabled() ||
        !scrollRight->isEnabled() || !QMetaObject::invokeMethod(scrollDown, "clicked") ||
        !QMetaObject::invokeMethod(scrollRight, "clicked"))
    {
        return 34;
    }
    QCoreApplication::processEvents();
    if (arrivalList->property("contentY").toReal() <= 0 ||
        arrivalList->property("contentX").toReal() <= 0 || !scrollUp->isEnabled() ||
        !scrollLeft->isEnabled() || !QMetaObject::invokeMethod(scrollUp, "clicked") ||
        !QMetaObject::invokeMethod(scrollLeft, "clicked"))
    {
        return 35;
    }
    QCoreApplication::processEvents();
    if (arrivalList->property("contentY").toReal() != 0 ||
        arrivalList->property("contentX").toReal() != 0)
    {
        return 36;
    }

    const qreal narrowArrivalWidth = arrivalList->width();
    rootItem->setWidth(1400);
    if (!QTest::qWaitFor([&] {
            return arrivalList->width() > narrowArrivalWidth &&
                   arrivalList->property("contentWidth").toReal() <= arrivalList->width() &&
                   !horizontalScrollBar->isVisible() && !scrollLeft->isVisible() && !scrollRight->isVisible();
        }, 2000))
    {
        qCritical() << "Arrival scrollbar remained visible after widening:"
                    << "content width" << arrivalList->property("contentWidth")
                    << "viewport width" << arrivalList->width()
                    << "scrollbar visible" << horizontalScrollBar->isVisible();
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
