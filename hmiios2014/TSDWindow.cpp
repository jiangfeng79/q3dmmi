#include "TSDWindow.h"

#include <QtMath>

#include <QColor>
#include <QFontMetricsF>
#include <QPointF>
#include <QQuickWindow>
#include <QSGSimpleRectNode>
#include <QVector>

#include <cmath>

#include "geoTransform.h"
#include "landUseColors.h"
#include "EblMeasurement.h"
#include "mrt.h"
#include "SceneGraphMapRenderer.h"

static const std::uint64_t& mapDisplayMask(const std::shared_ptr<MapViewModel>& viewModel)
{
    Q_ASSERT(viewModel);
    return viewModel->displayMaskStorage();
}

TSDWindow::TSDWindow(BusInfoService* busInfoService, FlightTrackingService* flightTrackingService,
                     std::shared_ptr<MapViewModel> mapViewModel)
      : m_mapViewModel(mapViewModel),
      m_displayMask(mapDisplayMask(mapViewModel)),
      m_sgCoastal("./sgMap/singapore", COASTAL, COASTAL_TEXT, new ShapefileLayerParser("./sgMap/singapore"),
                  m_displayMask, *this),
      m_sgAmenities("./sgMap/singapore.osm-amenities", AMENITIES, AMENITIES_TEXT,
                    new ShapefileLayerParser("./sgMap/singapore.osm-amenities"), m_displayMask, *this),
      m_sgLandUsages("./sgMap/singapore.osm-landusages", LAND_USAGE, LAND_USAGE_TEXT,
                     new ShapefileLayerParser("./sgMap/singapore.osm-landusages", QString(), "type"), m_displayMask,
                     *this, MapLayer::FillMode::Fill),
      m_sgPlaces("./sgMap/singapore.osm-places", PLACES, PLACES_TEXT,
                 new ShapefileLayerParser("./sgMap/singapore.osm-places"), m_displayMask, *this),
      m_sgMRT("./sgMap/railways", MRT, MRT_TEXT, new ShapefileLayerParser("./sgMap/railways"), m_displayMask, *this),
      m_sgWaterArea("./sgMap/singapore.osm-waterareas", WATER_AREA, WATER_AREA_TEXT,
                    new ShapefileLayerParser("./sgMap/singapore.osm-waterareas"), m_displayMask, *this,
                    MapLayer::FillMode::Substract),
      m_sgBuilding("./sgMap/singapore.osm-buildings", BUILDING, BUILDING_TEXT,
                   new ShapefileLayerParser("./sgMap/singapore.osm-buildings"), m_displayMask, *this,
                   MapLayer::FillMode::Fill),
      m_sgMainRoads("./sgMap/singapore.osm-mainroads", MAIN_ROADS, MAIN_ROADS_TEXT,
                    new ShapefileLayerParser("./sgMap/singapore.osm-mainroads"), m_displayMask, *this),
      m_sgMotorWays("./sgMap/singapore.osm-motorways", MOTOR_WAYS, MOTOR_WAYS_TEXT,
                    new ShapefileLayerParser("./sgMap/singapore.osm-motorways"), m_displayMask, *this),
      m_sgMinorRoads("./sgMap/singapore.osm-minorroads", MINOR_ROADS, MINOR_ROADS_TEXT,
                     new ShapefileLayerParser("./sgMap/singapore.osm-minorroads"), m_displayMask, *this),
      m_sgAirWays("./sgMap/singapore.osm-aeroways", AIR_WAYS, AIR_WAYS_TEXT,
                  new ShapefileLayerParser("./sgMap/singapore.osm-aeroways"), m_displayMask, *this),
      m_sgManMade("./sgMap/singapore.osm-polygon", MAN_MADE, MAN_MADE_TEXT,
                  new ShapefileLayerParser("./sgMap/singapore.osm-polygon", "man_made"), m_displayMask, *this),
      m_sgFlightTrails(FLIGHT_TRAILS, FLIGHTS_TEXT, new FlightLayerParser(FlightLayerParser::Trails), m_displayMask,
                       *this),
      m_sgFlightMarkers(FLIGHTS, FLIGHTS_TEXT, new FlightLayerParser(FlightLayerParser::Markers), m_displayMask, *this,
                        LiveMapLayer::LabelStyle::Flight, MapLayer::FillMode::Fill),
      m_sgBusRouteLines(BUS_ROUTES, BUS_ROUTES_TEXT, new BusLayerParser(BusLayerParser::RouteLines), m_displayMask,
                        *this),
      m_sgBusRouteLines2(BUS_ROUTES2, BUS_ROUTES2_TEXT, new BusLayerParser(BusLayerParser::RouteLines), m_displayMask,
                         *this),
      m_sgBusStops(BUS_STOPS, BUS_STOPS_TEXT, new BusLayerParser(BusLayerParser::RouteStops), m_displayMask, *this),
      m_sgBusStops2(BUS_STOPS2, BUS_STOPS2_TEXT, new BusLayerParser(BusLayerParser::RouteStops), m_displayMask, *this),
      m_sgBusVehicles(BUS_TRACKS, BUS_TRACKS_TEXT, new BusLayerParser(BusLayerParser::Vehicles), m_displayMask, *this,
                      LiveMapLayer::LabelStyle::Bus, MapLayer::FillMode::Fill),
      m_sgBusWindshields(BUS_TRACKS_WINDSHIELD, BUS_TRACKS_TEXT, new BusLayerParser(BusLayerParser::VehicleWindshields),
                         m_displayMask, *this, LiveMapLayer::LabelStyle::Bus, MapLayer::FillMode::Fill),
      m_shader(0),
      m_busInfoService(busInfoService),
      m_flightTrackingService(flightTrackingService)
{
    Q_ASSERT(m_busInfoService);
    Q_ASSERT(m_flightTrackingService);

    m_baseLayers = {&m_sgCoastal, &m_sgManMade};
    // Land-use fills come first so that they do not cover amenity and place points.
    m_staticLayers = {&m_sgLandUsages, &m_sgMRT,       &m_sgAmenities, &m_sgPlaces,  &m_sgBuilding,
                      &m_sgMainRoads, &m_sgMotorWays, &m_sgMinorRoads, &m_sgAirWays, &m_sgWaterArea};
    m_liveLayers = {&m_sgFlightTrails, &m_sgFlightMarkers, &m_sgBusRouteLines, &m_sgBusRouteLines2,
                    &m_sgBusStops,     &m_sgBusStops2,     &m_sgBusVehicles,   &m_sgBusWindshields};
    m_busRouteLayers = {&m_sgBusRouteLines, &m_sgBusRouteLines2, &m_sgBusStops,
                        &m_sgBusStops2};  // order is important for rendering
    m_busArrivalTimeLayers = {&m_sgBusVehicles, &m_sgBusWindshields};

    connect(&m_sgLandUsages, &MapLayer::geometryPublished, this, &TSDWindow::landUseTypesChanged,
            Qt::QueuedConnection);
#ifdef HMIIOS_ENABLE_3D_TERRAIN
    for (MapLayer* layer : {&m_sgMainRoads, &m_sgMinorRoads, &m_sgMotorWays, &m_sgMRT, &m_sgAirWays})
        connect(layer, &MapLayer::geometryPublished, this, &TSDWindow::terrainRoadSourcesChanged, Qt::QueuedConnection);
    connect(&m_sgBuilding, &MapLayer::geometryPublished, this, [this] {
        m_terrainBuildingLabels.reset(m_sgBuilding.geometry());
        ++m_terrainBuildingLabelsRevision;
        emit terrainBuildingLabelsChanged();
    }, Qt::QueuedConnection);
#endif
    // Build the road network once so the bus route line parsers can route
    // between consecutive stops along real roads instead of straight lines.
    // The shapefiles are read relative to the working directory (the build
    // bin folder), matching how the other map layers are loaded.
    if (m_roadGraph->build("./sgMap/singapore.osm-mainroads", "./sgMap/singapore.osm-minorroads",
                           "./sgMap/singapore.osm-motorways"))
    {
        static_cast<BusLayerParser*>(m_sgBusRouteLines.parser())->setRoadGraph(m_roadGraph.get());
        static_cast<BusLayerParser*>(m_sgBusRouteLines2.parser())->setRoadGraph(m_roadGraph.get());
    }

#ifdef HMIIOS_ENABLE_3D_TERRAIN
    m_terrainBusRoutes = std::make_shared<const QList<BusRoute>>(m_busInfoService->activeRoutes());
    connect(m_busInfoService, &BusInfoService::routesChanged, this, [this] {
        m_terrainBusRoutes = std::make_shared<const QList<BusRoute>>(m_busInfoService->activeRoutes());
        emit terrainRoadSourcesChanged();
    });
#endif
    connect(m_busInfoService, &BusInfoService::stateChanged, this, [this] {
        rebuildBusRouteLayers();
        rebuildBusArrivalInfoLayers();
        renderLater();
    });
    connect(m_flightTrackingService, &FlightTrackingService::trackingTableChanged, this,
            &TSDWindow::updateFlightLayers);
    connect(m_mapViewModel.get(), &MapViewModel::mapOperationModeChanged, this, [this] {
        setMapOpMask(m_mapViewModel->mapOperationMode() == static_cast<int>(EBL) ? EBL : PAN);
    });

    // bool bOK = connect(&(G_P_MAINWINDOW->UIQueue), SIGNAL(signal_send_msg()), this, SLOT(slot_process_msg()));
    // assert(bOK);
}

TSDWindow::~TSDWindow() = default;

QVariantList TSDWindow::landUseTypes() const
{
    const auto geometry = m_sgLandUsages.geometry();
    QVariantList types;
    for (size_t category = 0; category < geometry->categories.size(); ++category)
        types.append(QVariantMap{{QStringLiteral("type"), QString::fromStdString(geometry->categories[category])},
                                 {QStringLiteral("color"), landUseTypeColor(static_cast<int>(category))}});
    return types;
}

void TSDWindow::setHiddenLandUseTypes(const QStringList& types)
{
    m_sgLandUsages.setHiddenCategories(QSet<QString>(types.cbegin(), types.cend()));
    renderLater();
}

#ifdef HMIIOS_ENABLE_3D_TERRAIN
TerrainContours TSDWindow::terrainContours() const
{
    return {m_sgCoastal.geometry(), m_sgManMade.geometry(), m_sgWaterArea.geometry()};
}

TerrainRoadSources TSDWindow::terrainRoadSources() const
{
    return {m_sgMainRoads.geometry(), m_sgMinorRoads.geometry(), m_sgMotorWays.geometry(), m_sgMRT.geometry(),
            m_terrainBusRoutes, m_roadGraph, m_sgAirWays.geometry()};
}

QVariantList TSDWindow::terrainBuildingLabels(const QRectF& bounds) const
{
    return m_terrainBuildingLabels.inBounds(bounds);
}

#endif

QSGNode* TSDWindow::updateSceneGraph(QSGNode* oldNode, const QSizeF& size, QQuickWindow* quickWindow)
{
    if (size.isEmpty() || !quickWindow)
    {
        delete oldNode;
        return nullptr;
    }

    if (!m_sceneGraphPrepared)
    {
        m_sgCoastal.buildLayer(m_sgCoastal.m_property, 0);
        m_sgManMade.buildLayer(m_sgCoastal.m_property, 0);
        for (StaticMapLayer* layer : m_staticLayers)
        {
            layer->buildLayer(m_sgCoastal.m_property, 0);
        }
        m_sceneGraphPrepared = true;
    }

    rebuildLiveLayers();

    QVector<MapLayer*> layers;
    layers.reserve(m_baseLayers.size() + m_staticLayers.size() + m_liveLayers.size());
    for (MapLayer* layer : m_baseLayers)
        layers.append(layer);
    for (MapLayer* layer : m_staticLayers)
        layers.append(layer);
    for (MapLayer* layer : m_liveLayers)
        layers.append(layer);

    const qreal now = static_cast<qreal>(clock()) / CLOCKS_PER_SEC;
    qreal effectiveScale = m_sgCoastal.m_property.scale * m_fScaleFactor;
    if (m_mapViewModel->autoZoom())
    {
        effectiveScale *= qAbs(qSin(now * 0.1));
    }
    const qreal rotationDegrees = qRadiansToDegrees(m_dRotationAngle)
                                  + (m_mapViewModel->autoSwing() ? qSin(now) * 10.0 : 0.0);

    QMatrix4x4 mapMatrix;
    mapMatrix.translate(size.width() / 2.0 + m_fMapCenterDeltaX * m_fScaleFactor,
                        size.height() / 2.0 + m_fMapCenterDeltaY * m_fScaleFactor);
    mapMatrix.scale(effectiveScale, -effectiveScale, 1.0);
    mapMatrix.rotate(rotationDegrees, 0.0, 0.0, 1.0);

    QSGNode* root = SceneGraphMapRenderer::update(oldNode, layers, &m_sgWaterArea, size, mapMatrix, effectiveScale,
                                                 m_mapViewModel->shaderToys(), quickWindow->effectiveDevicePixelRatio());
    QSGNode* overlay = SceneGraphMapRenderer::overlayNode(root);
    SceneGraphMapRenderer::beginOverlay(overlay);
    SceneGraphMapRenderer::addRect(overlay, QRectF(0, 0, 300, 80), QColor(5, 12, 25, 180));

    const MapProperty& property = m_sgCoastal.m_property;
    const auto mapPointToScreen = [&mapMatrix, &property](double longitude, double latitude) {
        const qreal x = (longitude - property.centerX) * property.mapBuildScale;
        const qreal mercatorY = WGS84_TO_WGS84WEBMERCATOR(latitude);
        const qreal y = (mercatorY - property.centerY) * property.mapBuildScale;
        const QVector3D screen = mapMatrix.map(QVector3D(x, y, 0.0f));
        return QPointF(screen.x(), screen.y());
    };

    QFont labelFont(QStringLiteral("Tahoma"));
    labelFont.setPixelSize(12);
    const QColor labelColor(255, 255, 255, 127);
    const QFontMetricsF labelMetrics(labelFont);
    const MapLayerRenderContext layerContext = {
        1.0,
        qCeil(size.width()),
        qCeil(size.height()),
        mapPointToScreen,
        [overlay, quickWindow, labelFont, labelColor](int x, int y, const QString& text) {
            SceneGraphMapRenderer::addText(overlay, quickWindow, QPointF(x, y), text, labelFont, labelColor);
        },
        [overlay, quickWindow, labelFont, labelColor, rotationDegrees](const QPointF& point, const QString& text,
                                                                      qreal angle, bool followsMapRotation) {
            SceneGraphMapRenderer::addText(overlay, quickWindow, point, text, labelFont, labelColor,
                                           followsMapRotation ? angle - rotationDegrees : angle,
                                           SceneGraphMapRenderer::TextAnchor::AboveCenter);
        },
        labelMetrics.ascent(),
        labelMetrics.descent()};

    const auto renderLayerText = [&layerContext](MapLayer& layer) { layer.drawText(layerContext); };
    if (effectiveScale > 0.6)
    {
        renderLayerText(m_sgBuilding);
        renderLayerText(m_sgLandUsages);
        renderLayerText(m_sgMotorWays);
        renderLayerText(m_sgMainRoads);
        renderLayerText(m_sgMinorRoads);
        renderLayerText(m_sgMRT);
    }
    if (effectiveScale > 0.1)
    {
        renderLayerText(m_sgWaterArea);
        renderLayerText(m_sgAmenities);
        renderLayerText(m_sgPlaces);
        renderLayerText(m_sgManMade);
    }
    renderLayerText(m_sgFlightMarkers);
    renderLayerText(m_sgBusVehicles);
    if (effectiveScale > 0.5)
    {
        renderLayerText(m_sgBusRouteLines);
        renderLayerText(m_sgBusRouteLines2);
    }

    if (m_displayMask & MRT_POINT)
    {
        for (const MrtPointGroup& group : mrtPointGroups)
        {
            QVector<QPointF> points;
            points.reserve(group.count);
            for (int i = group.first; i < group.first + group.count; ++i)
            {
                points.append(mapPointToScreen(mrt[i * 2], mrt[i * 2 + 1]));
            }
            SceneGraphMapRenderer::addPoints(overlay, points, SceneGraphMapRenderer::layerColor(group.colorIndex), 12.0);
        }
    }

    const qreal compassRadius = 46.0;
    const QPointF compassCenter(size.width() - 60.0, 60.0);
    QVector<QPointF> compassCircle;
    for (int i = 0; i <= 48; ++i)
    {
        const qreal angle = qreal(i) * 6.28318530717958647692 / 48.0;
        compassCircle.append(compassCenter + QPointF(qCos(angle) * compassRadius, qSin(angle) * compassRadius));
    }
    SceneGraphMapRenderer::addPolyline(overlay, compassCircle, QColor(235, 235, 235, 210), 2.0);
    auto rotateCompassPoint = [compassCenter, rotationDegrees](const QPointF& point) {
        const qreal radians = qDegreesToRadians(-rotationDegrees);
        const QPointF relative = point - compassCenter;
        return compassCenter + QPointF(relative.x() * qCos(radians) - relative.y() * qSin(radians),
                                       relative.x() * qSin(radians) + relative.y() * qCos(radians));
    };
    QVector<QPointF> compassArrow = {
        compassCenter + QPointF(0, -compassRadius + 8), compassCenter + QPointF(-6, 8),
        compassCenter + QPointF(0, 4), compassCenter + QPointF(6, 8)};
    for (QPointF& point : compassArrow)
        point = rotateCompassPoint(point);
    SceneGraphMapRenderer::addPolygon(overlay, compassArrow, QColor(235, 75, 75, 230));
    SceneGraphMapRenderer::addText(overlay, quickWindow, compassCenter + QPointF(0, -compassRadius + 20),
                                   QStringLiteral("N"), labelFont, QColor(255, 255, 255, 230));
    SceneGraphMapRenderer::addText(overlay, quickWindow, compassCenter + QPointF(0, compassRadius - 5),
                                   QStringLiteral("S"), labelFont, QColor(255, 255, 255, 230));
    QFont headingFont(QStringLiteral("Tahoma"));
    headingFont.setPixelSize(10);
    SceneGraphMapRenderer::addText(
        overlay, quickWindow, compassCenter + QPointF(0, compassRadius + 16),
        QStringLiteral("%1°").arg(std::fmod(rotationDegrees + 360.0, 360.0), 0, 'f', 0), headingFont,
        QColor(255, 255, 255, 230));

    QFont hudFont(QStringLiteral("Courier New"));
    hudFont.setPixelSize(16);
    hudFont.setBold(true);
    auto addHudText = [overlay, quickWindow, &hudFont](int x, int y, const QString& text) {
        SceneGraphMapRenderer::addText(overlay, quickWindow, QPointF(x, y), text, hudFont,
                                       QColor(255, 255, 255, 127));
    };

    const QMatrix4x4 inverseMap = mapMatrix.inverted();
    const QVector3D cursorMap = inverseMap.map(QVector3D(m_iMousePosX, m_iMousePosY, 0.0f));
    const qreal mapLongitude = property.centerX + cursorMap.x() / property.mapBuildScale;
    const qreal mapLatitude = WGS84WEBMERCATOR_TO_WGS84(property.centerY + cursorMap.y() / property.mapBuildScale);
    addHudText(10, 18, QString("Coord: [%1,%2]").arg(mapLongitude, 6, 'f', 6, QChar('0'))
                                                 .arg(mapLatitude, 6, 'f', 6, QChar('0')));
    addHudText(10, 36, QString("Scale: [%1]").arg(effectiveScale, 6, 'f', 6, QChar('0')));
    addHudText(10, 54, QStringLiteral("1 NM:"));
    SceneGraphMapRenderer::addPolyline(
        overlay, {QPointF(84, 54), QPointF(84 + 1852 * effectiveScale, 54)}, QColor(255, 255, 255, 127), 1.0);
    addHudText(10, 72, QString("Refresh Rate: %1").arg(m_fps, 4, 10, QChar(' ')));

    if ((m_displayMask & MRT_POINT_TEXT) && effectiveScale > 0.5)
    {
        constexpr int stationCount = sizeof(mrt) / sizeof(float) / 2;
        for (int i = 0; i < stationCount; ++i)
        {
            const QPointF point = mapPointToScreen(mrt[i * 2], mrt[i * 2 + 1]);
            if (QRectF(QPointF(0, 0), size).contains(point))
            {
                SceneGraphMapRenderer::addText(overlay, quickWindow, point,
                                               QString::fromLatin1(mrt_name[i]), labelFont, labelColor, 0.0,
                                               SceneGraphMapRenderer::TextAnchor::AboveCenter);
            }
        }
    }

    const QList<BusRoute>& activeRoutes = m_busInfoService->activeRoutes();
    const QString& currentBusNo = m_busInfoService->currentBusNo();
    const BusStopSnapshot& currentSnapshot = m_busInfoService->currentSnapshot();
    if ((m_displayMask & BUS_ROUTES) && !activeRoutes.isEmpty())
    {
        int pointCount = 0;
        for (const BusRoute& route : activeRoutes)
        {
            for (const RouteStop& stop : route.stops)
            {
                if (stop.stop.latitude != 0.0 || stop.stop.longitude != 0.0)
                    ++pointCount;
            }
        }
        addHudText(10, 100, QString("Bus Route: %1 (%2 stops)").arg(currentBusNo).arg(pointCount));
    }
    if ((m_displayMask & BUS_TRACKS) && !currentSnapshot.busStopCode.isEmpty())
    {
        addHudText(10, 120,
                   QString("Bus Track Stop: %1 (%2 services, Updated %3)")
                       .arg(currentSnapshot.busStopCode)
                       .arg(currentSnapshot.services.size())
                       .arg(currentSnapshot.lastUpdated.toString(QStringLiteral("hh:mm:ss"))));
    }

    if (m_uiMapOpMask == EBL)
    {
        const QPointF center(m_iMouseInitX, m_iMouseInitY);
        const qreal radius = std::hypot(qreal(m_iMouseDeltaX), qreal(m_iMouseDeltaY));
        QVector<QPointF> circle{center};
        QVector<QPointF> outline;
        for (int i = 0; i <= 64; ++i)
        {
            const qreal angle = qreal(i) * 6.28318530717958647692 / 64.0;
            const QPointF point = center + QPointF(qCos(angle) * radius, qSin(angle) * radius);
            circle.append(point);
            outline.append(point);
        }
        SceneGraphMapRenderer::addPolygon(overlay, circle, SceneGraphMapRenderer::layerColor(16));
        SceneGraphMapRenderer::addPolyline(overlay, outline, SceneGraphMapRenderer::layerColor(3), 1.0);
        if (m_bMouseIsPressing)
        {
            SceneGraphMapRenderer::addPolyline(overlay, {center, QPointF(m_iMousePosX, m_iMousePosY)},
                                               SceneGraphMapRenderer::layerColor(3), 1.0);
            const qreal angle = std::atan2(qreal(m_iMousePosY - m_iMouseInitY),
                                           qreal(m_iMousePosX - m_iMouseInitX)) * 180.0
                                / 3.14159265358979323846 + 90.0;
            const auto distance = eblDistanceMetres(mapMatrix, property, center,
                                                     center + QPointF(m_iMouseDeltaX, m_iMouseDeltaY));
            addHudText(m_iMousePosX + 15, m_iMousePosY + 20,
                       QString("Angle: %1, Dist: %2").arg(angle, 5, 'f', 1, QChar('0'))
                           .arg(distance ? QString::number(*distance, 'f', 1) + QStringLiteral(" m")
                                         : QStringLiteral("--")));
        }
    }

    SceneGraphMapRenderer::endOverlay(overlay);
    ++m_fpsCounter;
    if (m_fMotionSpeed > 0)
    {
        m_fMapCenterDeltaX += m_fMotionSpeed / 50 * cos(m_fMotionDir);
        m_fMapCenterDeltaY += m_fMotionSpeed / 50 * sin(m_fMotionDir);
        m_fMapPrevCenterDeltaX = m_fMapCenterDeltaX;
        m_fMapPrevCenterDeltaY = m_fMapCenterDeltaY;
        m_fMotionSpeed -= 50 / m_fScaleFactor;
        emit cameraChanged();
    }

    sceneGraphFrameRendered(size, quickWindow->effectiveDevicePixelRatio());
    return root;
}

void TSDWindow::updateFlightLayers()
{
    const TrackingTable& table = m_flightTrackingService->trackingTable();
    if (m_sgFlightTrails.m_parser)
    {
        static_cast<FlightLayerParser*>(m_sgFlightTrails.m_parser)->setTable(table);
    }
    if (m_sgFlightMarkers.m_parser)
    {
        static_cast<FlightLayerParser*>(m_sgFlightMarkers.m_parser)->setTable(table);
    }
    m_sgFlightTrails.markDirty();
    m_sgFlightMarkers.markDirty();
}

// Rebuild the live flight layers from the latest tracking table. The base
// property is the coastal layer's, so live geometry shares the same map space.
void TSDWindow::rebuildLiveLayers()
{
    for (LiveMapLayer* layer : m_liveLayers)
    {
        layer->rebuild(m_sgCoastal.m_property, m_fScaleFactor);
    }
}

void TSDWindow::centerMap()
{
    setMapCenter(0, 0);
    setScaleFactor(1);
}

void TSDWindow::selectShader(uint shaderId)
{
    m_shader = shaderId;
    qDebug() << "set shader to " << shaderId;
}

void TSDWindow::rebuildBusRouteLayers()
{
    std::array<QList<BusRoute>, 2> routesByDirection;
    for (const BusRoute& route : m_busInfoService->activeRoutes())
    {
        if (route.direction == 1 || route.direction == 2)
        {
            routesByDirection[route.direction - 1].append(route);
        }
    }

    for (size_t index = 0; index < m_busRouteLayers.size(); ++index)
    {
        auto* parser = static_cast<BusLayerParser*>(m_busRouteLayers[index]->parser());
        parser->setRoutes(routesByDirection[index % 2]);
        m_busRouteLayers[index]->markDirty();
    }
}

void TSDWindow::rebuildBusArrivalInfoLayers()
{
    for (LiveMapLayer* layer : m_busArrivalTimeLayers)
    {
        auto* parser = static_cast<BusLayerParser*>(layer->parser());
        parser->setRoutes(m_busInfoService->activeRoutes());
        parser->setSnapshot(m_busInfoService->currentSnapshot());
        layer->markDirty();
    }
}
