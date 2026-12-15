#ifndef HMIIOS2014_H
#define HMIIOS2014_H

#include <QDebug>
#include <QKeyEvent>
#include <QMainWindow>
#include <QTranslator>

#include <memory>

#include "BusInfoService.h"
#include "AppConfigService.h"
#include "FlightTrackingService.h"
#include "MapViewModel.h"
#include "TSDWindow.h"
#include "appConfig.h"
#include "busArrivalWidget.h"
#include "mapFilterWidget.h"
#include "ui_hmiios2014.h"

class hmiios2014 : public QMainWindow
{
    Q_OBJECT

public:
    hmiios2014(QWidget* parent = 0);
    ~hmiios2014();
    AppConfigService* appConfigService() const { return m_configService; }
    BusInfoService* busInfoService() const { return m_busInfoService; }
    FlightTrackingService* flightTrackingService() const { return m_flightTrackingService; }
    MapViewModel* mapViewModel() const { return m_mapViewModel.get(); }
    void setStatusBarText(QString text);
    void setTsdWindow(TSDWindow* a_tsd);  // {m_tsd = a_tsd;}
    // the comms object
    // HmiiosComms UIQueue; //("168.99.88.80");

private:
    Ui::hmiios2014Class ui;
    QActionGroup* m_mapOpActionGroup;
    BusInfoService* m_busInfoService;
    FlightTrackingService* m_flightTrackingService;
    std::shared_ptr<MapViewModel> m_mapViewModel;
    AppConfigService* m_configService;
    TSDWindow* m_tsd;
    QWidget* m_tsdContainer;
    // MapFilterWidget * m_mapFilterWidget;

    QTranslator m_translatorChinese;  // contains the translations for this application
    QTranslator m_translatorDefault;  // contains the translations for qt

    QString getOrPromptAccountKey();
    void syncMapFilterCheckboxes();

    AppConfig::Database::ObserverId m_configObserverId = 0;
    bool m_configReady = false;
    bool m_syncingWindowConfig = false;
    bool m_fullscreenRequested = false;
    QString m_language = QStringLiteral("en");
    bool loadConfig();
    void saveConfig();
    AppConfig::Data currentConfig() const;
    void applyConfigChange(AppConfig::Field field, const AppConfig::Data& config);
    QString configValue(const QString& group, const QString& name) const;
    void updateConfigValue(const QString& group, const QString& name, const QString& value);
    void syncCameraConfig();
    void syncWindowConfig();
    void setFullscreenRequested(bool fullscreen);

signals:
    void signal_widget_resize(QRect rect);

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void moveEvent(QMoveEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool forwardTsdKeyEvent(QEvent* event);
    void switchTranslator(QTranslator& translator, const QString& filename);
    void changeEvent(QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private slots:
    void slot_setFps(int a_iFps);
    void on_actionSelect_triggered();
    void on_actionEBL_triggered();
    void on_actionMapLayerFilter_triggered();
    void on_actionCenterMap_triggered();
    void on_actionAutoZoom_triggered();
    void on_actionAutoSwing_triggered();
    void on_actionShaderToys_triggered();
    void on_actionVsync_triggered();
    void on_actionChineseLang_triggered();
    void on_actionDefaultLang_triggered();
    void on_actionBusRoute_triggered();
    void on_actionBusTrack_triggered();
    void on_actionClearBus_triggered();
    void slot_setMapFilter(TSDWindow::DisplayMaskBits layer_id, int state);

    // Floating bus arrival times widget.
    void slot_busArrivalSnapshotUpdated(const BusStopSnapshot& snapshot);
    void slot_busInfoCleared();
};

#endif  // HMIIOS2014_H
