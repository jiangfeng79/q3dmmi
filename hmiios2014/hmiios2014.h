#ifndef HMIIOS2014_H
#define HMIIOS2014_H

#include <QMainWindow>
#include <QTranslator>

#include <cstdint>
#include <memory>

#include "AppConfigService.h"
#include "BusInfoService.h"
#include "FlightTrackingService.h"
#include "MapViewModel.h"
#include "appConfig.h"

class QCloseEvent;
class QEvent;
class QKeyEvent;
class QMoveEvent;
class QQmlEngine;
class QQuickItem;
class QQuickWidget;
class QResizeEvent;
class QTimer;
class TSDWindow;

class hmiios2014 : public QMainWindow
{
    Q_OBJECT
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(int fps READ fps NOTIFY fpsChanged)
    Q_PROPERTY(bool fullscreen READ isFullscreen NOTIFY fullscreenChanged)
    Q_PROPERTY(bool vsyncEnabled READ vsyncEnabled NOTIFY settingsChanged)

public:
    explicit hmiios2014(QQmlEngine* qmlEngine, QWidget* parent = nullptr);
    ~hmiios2014() override;

    AppConfigService* appConfigService() const { return m_configService; }
    BusInfoService* busInfoService() const { return m_busInfoService; }
    FlightTrackingService* flightTrackingService() const { return m_flightTrackingService; }
    MapViewModel* mapViewModel() const { return m_mapViewModel.get(); }
    bool uiReady() const { return m_uiReady; }
    QString statusMessage() const { return m_statusMessage; }
    int fps() const { return m_fps; }
    bool isFullscreen() const { return isFullScreen(); }
    bool vsyncEnabled() const;

    Q_INVOKABLE void setFullscreenRequested(bool fullscreen);
    Q_INVOKABLE void setVsyncEnabled(bool enabled);
    Q_INVOKABLE void setMapOverlaySuppressed(bool suppressed);
    Q_INVOKABLE void exitApplication();
    Q_INVOKABLE void centerMap();
    Q_INVOKABLE int displayGroupState(const QString& group) const;
    Q_INVOKABLE void setDisplayGroup(const QString& group, int checkState);
    Q_INVOKABLE void setStatusMessage(const QString& message);
    Q_INVOKABLE QString savedAccountKey() const;
    Q_INVOKABLE bool saveAccountKey(const QString& accountKey);

protected:
    bool eventFilter(QObject* obj, QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void moveEvent(QMoveEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool forwardTsdKeyEvent(QEvent* event);

signals:
    void statusMessageChanged();
    void fpsChanged();
    void fullscreenChanged();
    void settingsChanged();
    void languageChanged();

private:
    AppConfigService* m_configService = nullptr;
    BusInfoService* m_busInfoService = nullptr;
    FlightTrackingService* m_flightTrackingService = nullptr;
    std::shared_ptr<MapViewModel> m_mapViewModel;
    TSDWindow* m_tsd = nullptr;
    QWidget* m_tsdContainer = nullptr;
    QQuickWidget* m_qmlWidget = nullptr;
    QQuickItem* m_mapViewport = nullptr;
    QQmlEngine* m_qmlEngine = nullptr;
    QTimer* m_statusTimer = nullptr;
    QTranslator m_translatorChinese;
    QTranslator m_translatorDefault;
    AppConfig::Database::ObserverId m_configObserverId = 0;
    bool m_configReady = false;
    bool m_syncingWindowConfig = false;
    bool m_fullscreenRequested = false;
    bool m_mapOverlaySuppressed = false;
    bool m_uiReady = false;
    int m_fps = 0;
    QString m_statusMessage;
    QString m_language = QStringLiteral("en");

    bool loadConfig();
    void saveConfig();
    AppConfig::Data currentConfig() const;
    void applyConfigChange(AppConfig::Field field, const AppConfig::Data& config);
    QString configValue(const QString& group, const QString& name) const;
    void updateConfigValue(const QString& group, const QString& name, const QString& value);
    void syncCameraConfig();
    void syncWindowConfig();
    void updateTsdGeometry();
    void switchTranslator(QTranslator& translator, const QString& filename);
    void setLayerBits(std::uint64_t baseLayer, int checkState);
    static bool hasLayer(std::uint64_t mask, std::uint64_t layer);

private slots:
    void slot_setFps(int fps);
};

#endif  // HMIIOS2014_H
