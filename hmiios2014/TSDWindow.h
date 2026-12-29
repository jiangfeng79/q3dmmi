#ifndef TSDWINDOW_H
#define TSDWINDOW_H

#include <QActionGroup>
#include <QApplication>
#include <QGuiApplication>
#include <QLabel>
#include <QMatrix4x4>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <qmath.h>

#include <array>
#include <functional>
#include <memory>
#include <time.h>

#include "BusInfoService.h"
#include "FlightTrackingService.h"
#include "MapLayer.h"
#include "MapViewModel.h"
#include "OpenglWindow.h"
#include "busLayerParser.h"
#include "busRoute.h"
#include "busTracker.h"
#include "flightLayerParser.h"
#include "roadGraph.h"
#ifdef HMIIOS_ENABLE_3D_TERRAIN
#include "CoastalTerrain.h"
#include "TerrainRoads.h"
#include "TerrainBuildingLabels.h"
#endif

class QQuickWindow;
class QSGNode;

class TSDWindow : public OpenglWindow
{
    Q_OBJECT
    friend class MapLayer;
    friend class BaseMapLayer;
    friend class StaticMapLayer;
    friend class LiveMapLayer;

public:
    enum DisplayMaskBits : std::uint64_t
    {
        COASTAL = 1,            // polygon
        COASTAL_TEXT = 1 << 1,  // polygon
        PLACES = 1 << 2,        // points
        PLACES_TEXT = 1 << 3,
        AMENITIES = 1 << 4,  // points
        AMENITIES_TEXT = 1 << 5,
        LAND_USAGE = 1 << 6,  // polygon
        LAND_USAGE_TEXT = 1 << 7,
        WATER_AREA = 1 << 8,  // polygon
        WATER_AREA_TEXT = 1 << 9,
        BUILDING = 1 << 10,  // polygon
        BUILDING_TEXT = 1 << 11,
        MAIN_ROADS = 1 << 12,  // lines
        MAIN_ROADS_TEXT = 1 << 13,
        MINOR_ROADS = 1 << 14,  // lines
        MINOR_ROADS_TEXT = 1 << 15,
        MOTOR_WAYS = 1 << 16,  // lines
        MOTOR_WAYS_TEXT = 1 << 17,
        AIR_WAYS = 1 << 18,  // lines
        AIR_WAYS_TEXT = 1 << 19,
        MRT = 1 << 20,  // lines
        MRT_TEXT = 1 << 21,
        MAN_MADE = 1 << 22,
        MAN_MADE_TEXT = 1 << 23,

        MRT_POINT = 1 << 24,           // points
        MRT_POINT_TEXT = 1 << 25,      // points
        FLIGHTS = 1 << 26,             // live airflight markers (SHPT_POLYGON)
        FLIGHTS_TEXT = 1 << 27,        // live airflight callsign labels
        FLIGHT_TRAILS = 1 << 28,       // live airflight trails (SHPT_ARC)
        FLIGHT_TRAILS_TEXT = 1 << 29,
        BUS_ROUTES = 1 << 30,          // bus route lines
        BUS_ROUTES_TEXT = 1ULL << 31,  // bus route stop labels
        BUS_ROUTES2 = 1ULL << 32,      // bus route lines2
        BUS_ROUTES2_TEXT = 1ULL << 33,  // bus route stop labels for BUS_ROUTES2
        BUS_STOPS = 1ULL << 34,        // bus stop nodes
        BUS_STOPS_TEXT = 1ULL << 35,   // bus stop labels
        BUS_STOPS2 = 1ULL << 36,  // return-direction bus stop nodes
        BUS_STOPS2_TEXT = 1ULL << 37,  // return-direction bus stop labels
        BUS_TRACKS = 1ULL << 38,       // bus tracking symbols
        BUS_TRACKS_TEXT = 1ULL << 39,  // bus tracking vehicle labels
        BUS_TRACKS_WINDSHIELD = 1ULL << 40,
    };

    unsigned int myLog2(uint64_t value)
    {
        unsigned int targetlevel = 0;
        while (value >>= 1)
        {
            ++targetlevel;
        }
        return targetlevel;
    }

    TSDWindow(BusInfoService* busInfoService, FlightTrackingService* flightTrackingService,
              std::shared_ptr<MapViewModel> mapViewModel);
    ~TSDWindow();
    QSGNode* updateSceneGraph(QSGNode* oldNode, const QSizeF& size, QQuickWindow* quickWindow);

    void centerMap();
    // 2D land-use sub-filter: the types (name and colour) present in the loaded layer.
    QVariantList landUseTypes() const;
    void setHiddenLandUseTypes(const QStringList& types);
#ifdef HMIIOS_ENABLE_3D_TERRAIN
    TerrainContours terrainContours() const;
    TerrainRoadSources terrainRoadSources() const;
    QVariantList terrainBuildingLabels(const QRectF& bounds) const;
    int terrainBuildingLabelsRevision() const { return m_terrainBuildingLabelsRevision; }
#endif

signals:
    void landUseTypesChanged();
#ifdef HMIIOS_ENABLE_3D_TERRAIN
    void terrainRoadSourcesChanged();
    void terrainBuildingLabelsChanged();
#endif

protected:
    virtual void selectShader(uint shaderId);

private:
    uint m_shader = 0;
    std::shared_ptr<MapViewModel> m_mapViewModel;
    const std::uint64_t& m_displayMask;
    bool m_sceneGraphPrepared = false;

    BaseMapLayer m_sgCoastal;
    BaseMapLayer m_sgManMade;

    StaticMapLayer m_sgWaterArea;
    StaticMapLayer m_sgAmenities;
    StaticMapLayer m_sgPlaces;
    StaticMapLayer m_sgLandUsages;
    StaticMapLayer m_sgMRT;
    StaticMapLayer m_sgBuilding;
#ifdef HMIIOS_ENABLE_3D_TERRAIN
    TerrainBuildingLabels m_terrainBuildingLabels;
    int m_terrainBuildingLabelsRevision = 0;
#endif
    StaticMapLayer m_sgMainRoads;
    StaticMapLayer m_sgMotorWays;
    StaticMapLayer m_sgMinorRoads;
    StaticMapLayer m_sgAirWays;
    // Live airflight layers. Rendered through the normal map-layer passes
    // (trails as SHPT_ARC lines, markers as SHPT_POLYGON silhouettes) instead
    // of the old QPainter overlay. Their geometry is rebuilt through the
    // common live-layer loop.
    LiveMapLayer m_sgFlightTrails;
    LiveMapLayer m_sgFlightMarkers;

    // Kept alive until the route-layer workers have stopped.
    std::shared_ptr<RoadGraph> m_roadGraph = std::make_shared<RoadGraph>();

    // Live bus route and vehicle tracking layers.
    LiveMapLayer m_sgBusRouteLines;
    LiveMapLayer m_sgBusRouteLines2;
    LiveMapLayer m_sgBusStops;
    LiveMapLayer m_sgBusStops2;
    LiveMapLayer m_sgBusVehicles;
    LiveMapLayer m_sgBusWindshields;

    QVector<BaseMapLayer*> m_baseLayers;
    QVector<StaticMapLayer*> m_staticLayers;
    QVector<LiveMapLayer*> m_liveLayers;
    QVector<LiveMapLayer*> m_busRouteLayers;
    QVector<LiveMapLayer*> m_busArrivalTimeLayers;

    BusInfoService* m_busInfoService;
    FlightTrackingService* m_flightTrackingService;

#ifdef HMIIOS_ENABLE_3D_TERRAIN
    std::shared_ptr<const QList<BusRoute>> m_terrainBusRoutes = std::make_shared<const QList<BusRoute>>();
#endif

    void rebuildBusRouteLayers();
    void rebuildBusArrivalInfoLayers();
    void rebuildLiveLayers();
    void updateFlightLayers();
};

#endif  // TSDWINDOW_H
