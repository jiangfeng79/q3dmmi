#ifndef HMIIOS2014_H
#define HMIIOS2014_H

#include <QTranslator>

#include <cstdint>
#include <memory>

#include "AppConfigService.h"
#include "BusInfoService.h"
#include "FlightTrackingService.h"
#include "MapViewModel.h"
#include "PresentationWindow.h"
#include "appConfig.h"

class QCloseEvent;
class QEvent;
class QMoveEvent;
class QQmlEngine;
class QQuickItem;
class QQuickView;
class QResizeEvent;
class QTimer;
class TSDMapItem;
class TSDWindow;

class hmiios2014 : public PresentationWindow
{
    Q_OBJECT
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(int fps READ fps NOTIFY fpsChanged)
    Q_PROPERTY(bool fullscreen READ isFullscreen NOTIFY fullscreenChanged)
    Q_PROPERTY(bool maximized READ isMaximized NOTIFY windowStateChanged)
    Q_PROPERTY(bool vsyncEnabled READ vsyncEnabled NOTIFY settingsChanged)
    Q_PROPERTY(QVariantList mapLandUseTypes READ mapLandUseTypes NOTIFY mapLandUseTypesChanged)
#ifdef HMIIOS_ENABLE_3D_TERRAIN
    Q_PROPERTY(QVariant terrainRoadSources READ terrainRoadSources NOTIFY terrainRoadSourcesChanged)
    Q_PROPERTY(int terrainBuildingLabelsRevision READ terrainBuildingLabelsRevision NOTIFY terrainBuildingLabelsChanged)
#endif

public:
    explicit hmiios2014(QQmlEngine* qmlEngine, QWidget* parent = nullptr);
    ~hmiios2014() override;

    bool uiReady() const { return m_uiReady; }
    QString statusMessage() const { return m_statusMessage; }
    int fps() const { return m_fps; }
    bool isFullscreen() const { return isFullScreen(); }
    bool vsyncEnabled() const;
    QVariantList mapLandUseTypes() const;

    Q_INVOKABLE void setFullscreenRequested(bool fullscreen);
    Q_INVOKABLE void minimizeWindow();
    Q_INVOKABLE void toggleMaximized();
    Q_INVOKABLE void startWindowMove();
    Q_INVOKABLE void startWindowResize(int edges);
    Q_INVOKABLE void setVsyncEnabled(bool enabled);
    Q_INVOKABLE void exitApplication();
    Q_INVOKABLE void centerMap();
    Q_INVOKABLE int displayGroupState(const QString& group) const;
    Q_INVOKABLE void setDisplayGroup(const QString& group, int checkState);
    Q_INVOKABLE void setStatusMessage(const QString& message);
    Q_INVOKABLE QString savedAccountKey() const;
#ifdef HMIIOS_ENABLE_3D_TERRAIN
    Q_INVOKABLE QVariant terrainContours() const;
    Q_INVOKABLE QVariantList terrainRailwayStations() const;
    QVariant terrainRoadSources() const;
    int terrainBuildingLabelsRevision() const;
    Q_INVOKABLE QVariantList terrainBuildingLabels(const QRectF& bounds) const;
    Q_INVOKABLE QColor terrainLayerColor(int index) const;
    Q_INVOKABLE QString terrainFlightLabel(const QString& callsign, int altitudeFeet) const;
    Q_INVOKABLE QString terrainBusLabel(const QString& service, const QString& queue, const QVariantMap& bus) const;
#endif
    Q_INVOKABLE bool saveAccountKey(const QString& accountKey);

protected:
    void moveEvent(QMoveEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;

signals:
    void statusMessageChanged();
    void fpsChanged();
    void fullscreenChanged();
    void windowStateChanged();
    void settingsChanged();
    void languageChanged();
    void mapLandUseTypesChanged();
#ifdef HMIIOS_ENABLE_3D_TERRAIN
    void terrainRoadSourcesChanged();
    void terrainBuildingLabelsChanged();
#endif

private:
    AppConfigService* m_configService = nullptr;
    BusInfoService* m_busInfoService = nullptr;
    FlightTrackingService* m_flightTrackingService = nullptr;
    std::shared_ptr<MapViewModel> m_mapViewModel;
    TSDWindow* m_tsd = nullptr;
    QQuickView* m_qmlView = nullptr;
    TSDMapItem* m_mapRendererItem = nullptr;
    QQmlEngine* m_qmlEngine = nullptr;
    QTimer* m_statusTimer = nullptr;
    QTranslator m_translatorChinese;
    QTranslator m_translatorDefault;
    AppConfig::Database::ObserverId m_configObserverId = 0;
    bool m_configReady = false;
    bool m_syncingWindowConfig = false;
    bool m_vsyncChangePending = false;
    bool m_fullscreenRequested = false;
    bool m_uiReady = false;
    int m_fps = 0;
    QString m_statusMessage;
    QString m_language = QStringLiteral("en");

    bool loadConfig();
    void saveConfig();
    AppConfig::Data currentConfig() const;
    void applyConfigChange(AppConfig::Field field, const AppConfig::Data& config);
    void applyPresentationVsync();
    QString configValue(const QString& group, const QString& name) const;
    void updateConfigValue(const QString& group, const QString& name, const QString& value);
    void syncCameraConfig();
    void syncWindowConfig();
    void syncLandUseFilter();
    void switchTranslator(QTranslator& translator, const QString& filename);
    void setLayerBits(std::uint64_t baseLayer, int checkState);
    static bool hasLayer(std::uint64_t mask, std::uint64_t layer);

private slots:
    void slot_setFps(int fps);
};

#endif  // HMIIOS2014_H
