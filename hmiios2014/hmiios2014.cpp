#include "hmiios2014.h"

#include <QCloseEvent>
#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMoveEvent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QSaveFile>
#include <QScopedValueRollback>
#include <QTimer>
#include <QUrl>
#include <QWindow>
#include <qqml.h>

#include <limits>

#include "TSDMapItem.h"
#include "TSDWindow.h"
#ifdef HMIIOS_ENABLE_3D_TERRAIN
#include "AircraftGeometry.h"
#include "SceneGraphMapRenderer.h"
#include "TerrainBuildingLabelItem.h"
#include "TerrainFlightTrailGeometry.h"
#include "TerrainGeometry.h"
#include "TerrainLandUseGeometry.h"
#include "TerrainRoadGeometry.h"
#include "liveMarkerLabels.h"
#include "mrt.h"
#include "ocean_fft/OceanFftTexture.h"
#endif

hmiios2014::hmiios2014(QQmlEngine* qmlEngine, QWidget* parent)
    : PresentationWindow(parent),
      m_busInfoService(new BusInfoService(this)),
      m_flightTrackingService(new FlightTrackingService(this)),
      m_mapViewModel(std::make_shared<MapViewModel>()),
      m_configService(new AppConfigService(this)),
      m_qmlEngine(qmlEngine)
{
    setWindowFlag(Qt::FramelessWindowHint);
    resize(1280, 800);
    setWindowTitle(tr("HMIIOS"));
    if (!m_qmlEngine)
    {
        qCritical() << "A QML engine is required to create the main interface";
        return;
    }

    qmlRegisterType<TSDMapItem>("HMIIOS", 1, 0, "MapRenderer");
    m_qmlView = new QQuickView(m_qmlEngine, nullptr);
    setPresentationView(m_qmlView);
    m_qmlView->setResizeMode(QQuickView::SizeRootObjectToView);
    m_qmlView->setColor(QColor(Qt::transparent));
    m_qmlView->rootContext()->setContextProperty(QStringLiteral("appConfig"), m_configService);
    m_qmlView->rootContext()->setContextProperty(QStringLiteral("busInfo"), m_busInfoService);
    m_qmlView->rootContext()->setContextProperty(QStringLiteral("flightTracking"), m_flightTrackingService);
    m_qmlView->rootContext()->setContextProperty(QStringLiteral("mapViewModel"), m_mapViewModel.get());
    m_qmlView->rootContext()->setContextProperty(QStringLiteral("controller"), this);
#ifdef HMIIOS_ENABLE_3D_TERRAIN
    qmlRegisterType<TerrainGeometry>("HMIIOS.Terrain", 1, 0, "TerrainGeometry");
    qmlRegisterType<TerrainBuildingLabelItem>("HMIIOS.Terrain", 1, 0, "TerrainBuildingLabelItem");
    qmlRegisterType<OceanFftTexture>("HMIIOS.Terrain", 1, 0, "OceanFftTexture");
    qmlRegisterType<AircraftGeometry>("HMIIOS.Terrain", 1, 0, "AircraftGeometry");
    qmlRegisterType<TerrainRoadGeometry>("HMIIOS.Terrain", 1, 0, "TerrainRoadGeometry");
    qmlRegisterType<TerrainLandUseGeometry>("HMIIOS.Terrain", 1, 0, "TerrainLandUseGeometry");
    qmlRegisterType<TerrainFlightTrailGeometry>("HMIIOS.Terrain", 1, 0, "TerrainFlightTrailGeometry");
    m_qmlView->rootContext()->setContextProperty(QStringLiteral("terrain3DAvailable"), true);
#else
    m_qmlView->rootContext()->setContextProperty(QStringLiteral("terrain3DAvailable"), false);
#endif
    m_qmlView->setSource(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (m_qmlView->status() == QQuickView::Error || !m_qmlView->rootObject())
    {
        for (const QQmlError& error : m_qmlView->errors())
        {
            qCritical().noquote() << error.toString();
        }
        return;
    }

    QWidget* viewContainer = QWidget::createWindowContainer(m_qmlView, this);
    viewContainer->setFocusPolicy(Qt::StrongFocus);
    setCentralWidget(viewContainer);
    m_mapRendererItem = m_qmlView->rootObject()->findChild<TSDMapItem*>(QStringLiteral("mapViewport"));
    if (!m_mapRendererItem)
    {
        qCritical() << "QML main view is missing the map renderer";
        return;
    }

    m_tsd = new TSDWindow(m_busInfoService, m_flightTrackingService, m_mapViewModel);
    m_mapRendererItem->setRenderer(m_tsd);
    connect(m_tsd, &TSDWindow::landUseTypesChanged, this, &hmiios2014::mapLandUseTypesChanged);
    connect(m_configService, &AppConfigService::valuesChanged, this, &hmiios2014::syncLandUseFilter);
#ifdef HMIIOS_ENABLE_3D_TERRAIN
    connect(m_tsd, &TSDWindow::terrainRoadSourcesChanged, this, &hmiios2014::terrainRoadSourcesChanged);
    connect(m_tsd, &TSDWindow::terrainBuildingLabelsChanged, this, &hmiios2014::terrainBuildingLabelsChanged);
    connect(m_mapRendererItem, &QQuickItem::visibleChanged, m_tsd, [this] {
        const bool visible = m_mapRendererItem->isVisible();
        m_tsd->setAnimating(visible);
        if (visible)
            m_mapRendererItem->update();
    });
#endif
    connect(m_qmlView, &QQuickWindow::frameSwapped, m_tsd, &OpenglWindow::presentationSwapped, Qt::QueuedConnection);
    connect(m_mapRendererItem, &TSDMapItem::fullscreenToggleRequested, this,
            [this] { setFullscreenRequested(!isFullScreen()); });
    connect(m_mapRendererItem, &TSDMapItem::closeRequested, this, &hmiios2014::exitApplication);
    m_tsd->setAnimating(true);
    connect(this, &hmiios2014::languageChanged, this, [this] {
        if (m_qmlEngine)
        {
            m_qmlEngine->retranslate();
        }
    });

    m_flightTrackingService->start();
    connect(m_tsd, &TSDWindow::signal_setFps, this, &hmiios2014::slot_setFps);
    connect(m_tsd, &OpenglWindow::cameraChanged, this, &hmiios2014::syncCameraConfig);

    m_configObserverId = m_configService->database().addObserver(
        [this](AppConfig::Field field, const AppConfig::Data& config) { applyConfigChange(field, config); });
    loadConfig();
    syncLandUseFilter();
    if (!requestPresentationVsync(m_tsd->vsyncEnabled()))
    {
        qCritical() << "Unable to request the configured presentation swap interval";
        return;
    }
    emit settingsChanged();
    emit fullscreenChanged();
    QTimer::singleShot(0, this, [this] {
        m_configReady = true;
        syncWindowConfig();
    });

    m_statusTimer = new QTimer(this);
    m_statusTimer->setSingleShot(true);
    connect(m_statusTimer, &QTimer::timeout, this, [this] { setStatusMessage(QString()); });
    m_uiReady = true;
}

hmiios2014::~hmiios2014()
{
    m_configService->database().removeObserver(m_configObserverId);
    if (centralWidget())
    {
        delete takeCentralWidget();
    }

    else
    {
        delete m_qmlView;
    }
    m_qmlView = nullptr;
    delete m_tsd;
    m_tsd = nullptr;
    if (m_qmlEngine)
    {
        QQmlContext* context = m_qmlEngine->rootContext();
        context->setContextProperty(QStringLiteral("appConfig"), static_cast<QObject*>(nullptr));
        context->setContextProperty(QStringLiteral("busInfo"), static_cast<QObject*>(nullptr));
        context->setContextProperty(QStringLiteral("flightTracking"), static_cast<QObject*>(nullptr));
        context->setContextProperty(QStringLiteral("mapViewModel"), static_cast<QObject*>(nullptr));
        context->setContextProperty(QStringLiteral("controller"), static_cast<QObject*>(nullptr));
    }
    m_mapRendererItem = nullptr;
}

QVariantList hmiios2014::mapLandUseTypes() const
{
    return m_tsd ? m_tsd->landUseTypes() : QVariantList{};
}

void hmiios2014::syncLandUseFilter()
{
    if (!m_tsd)
        return;
    // The config service only accepts an array of names; QML reports anything else.
    const QString value = m_configService->values().value(QStringLiteral("display.landUsageHiddenTypes")).toString();
    QStringList types;
    for (const QJsonValue& type : QJsonDocument::fromJson(value.toUtf8()).array())
        types.append(type.toString());
    m_tsd->setHiddenLandUseTypes(types);
}

#ifdef HMIIOS_ENABLE_3D_TERRAIN
QVariant hmiios2014::terrainContours() const
{
    return QVariant::fromValue(m_tsd ? m_tsd->terrainContours() : TerrainContours{});
}

QVariant hmiios2014::terrainRoadSources() const
{
    return QVariant::fromValue(m_tsd ? m_tsd->terrainRoadSources() : TerrainRoadSources{});
}

int hmiios2014::terrainBuildingLabelsRevision() const
{
    return m_tsd ? m_tsd->terrainBuildingLabelsRevision() : 0;
}

QVariantList hmiios2014::terrainBuildingLabels(const QRectF& bounds) const
{
    return m_tsd ? m_tsd->terrainBuildingLabels(bounds) : QVariantList{};
}

QVariantList hmiios2014::terrainRailwayStations() const
{
    return mrtStations();
}

QColor hmiios2014::terrainLayerColor(int index) const
{
    return SceneGraphMapRenderer::layerColor(index);
}

QString hmiios2014::terrainFlightLabel(const QString& callsign, int altitudeFeet) const
{
    return flightMarkerLabel(callsign, altitudeFeet);
}

QString hmiios2014::terrainBusLabel(const QString& service, const QString& queue, const QVariantMap& bus) const
{
    return busMarkerLabel(service, queue, bus.value(QStringLiteral("estimatedArrival")).toString(),
                          bus.value(QStringLiteral("load")).toString(), bus.value(QStringLiteral("type")).toString());
}
#endif

AppConfig::Data hmiios2014::currentConfig() const
{
    AppConfig::Data config = m_configService->data();
    if (!m_tsd)
    {
        return config;
    }

    auto setValue = [&config](const QString& group, const QString& name, const QString& value) {
        for (AppConfig::Field field : AppConfig::fields())
        {
            if (AppConfig::fieldGroup(field) == group && AppConfig::fieldName(field) == name)
            {
                AppConfig::setFieldValue(config, field, value);
                return;
            }
        }
    };
    setValue(QStringLiteral("camera"), QStringLiteral("centerX"), QString::number(m_tsd->mapCenterX()));
    setValue(QStringLiteral("camera"), QStringLiteral("centerY"), QString::number(m_tsd->mapCenterY()));
    setValue(QStringLiteral("camera"), QStringLiteral("scale"), QString::number(m_tsd->scaleFactor()));
    setValue(QStringLiteral("camera"), QStringLiteral("rotationAngle"), QString::number(m_tsd->rotationAngle()));
    setValue(QStringLiteral("display"), QStringLiteral("mask"),
             QStringLiteral("0x%1").arg(m_mapViewModel->displayMask(), 16, 16, QLatin1Char('0')));
    setValue(QStringLiteral("display"), QStringLiteral("autoZoom"),
             m_mapViewModel->autoZoom() ? QStringLiteral("true") : QStringLiteral("false"));
    setValue(QStringLiteral("display"), QStringLiteral("autoSwing"),
             m_mapViewModel->autoSwing() ? QStringLiteral("true") : QStringLiteral("false"));
    setValue(QStringLiteral("display"), QStringLiteral("shaderToys"),
             m_mapViewModel->shaderToys() ? QStringLiteral("true") : QStringLiteral("false"));
    setValue(QStringLiteral("display"), QStringLiteral("mapOpMode"),
             QString::number(m_mapViewModel->mapOperationMode()));
    setValue(QStringLiteral("app"), QStringLiteral("language"), m_language);
    if (m_fullscreenRequested)
    {
        const QRect savedGeometry = normalGeometry();
        setValue(QStringLiteral("app"), QStringLiteral("windowGeometry"),
                 QStringLiteral("%1,%2,%3,%4")
                     .arg(savedGeometry.x())
                     .arg(savedGeometry.y())
                     .arg(savedGeometry.width())
                     .arg(savedGeometry.height()));
        setValue(QStringLiteral("app"), QStringLiteral("maximized"), QStringLiteral("false"));
        setValue(QStringLiteral("app"), QStringLiteral("fullscreen"), QStringLiteral("true"));
    }
    else
    {
        const QRect savedGeometry = isMaximized() ? normalGeometry() : geometry();
        setValue(QStringLiteral("app"), QStringLiteral("windowGeometry"),
                 QStringLiteral("%1,%2,%3,%4")
                     .arg(savedGeometry.x())
                     .arg(savedGeometry.y())
                     .arg(savedGeometry.width())
                     .arg(savedGeometry.height()));
        setValue(QStringLiteral("app"), QStringLiteral("maximized"),
                 isMaximized() ? QStringLiteral("true") : QStringLiteral("false"));
        setValue(QStringLiteral("app"), QStringLiteral("fullscreen"), QStringLiteral("false"));
    }
    return config;
}

QString hmiios2014::configValue(const QString& group, const QString& name) const
{
    return m_configService->value(group, name);
}

void hmiios2014::updateConfigValue(const QString& group, const QString& name, const QString& value)
{
    m_configService->setValue(group, name, value);
}

void hmiios2014::syncCameraConfig()
{
    if (!m_configReady || !m_tsd)
    {
        return;
    }

    AppConfig::Data config = m_configService->data();
    for (AppConfig::Field field : AppConfig::fields())
    {
        if (AppConfig::fieldGroup(field) != QStringLiteral("camera"))
        {
            continue;
        }

        switch (field)
        {
            case AppConfig::Field::CenterX:
                AppConfig::setFieldValue(
                    config, field, QString::number(m_tsd->mapCenterX(), 'g', std::numeric_limits<float>::max_digits10));
                break;
            case AppConfig::Field::CenterY:
                AppConfig::setFieldValue(
                    config, field, QString::number(m_tsd->mapCenterY(), 'g', std::numeric_limits<float>::max_digits10));
                break;
            case AppConfig::Field::Scale:
                AppConfig::setFieldValue(
                    config, field,
                    QString::number(m_tsd->scaleFactor(), 'g', std::numeric_limits<float>::max_digits10));
                break;
            case AppConfig::Field::RotationAngle:
                AppConfig::setFieldValue(
                    config, field,
                    QString::number(m_tsd->rotationAngle(), 'g', std::numeric_limits<double>::max_digits10));
                break;
            default: break;
        }
    }
    m_configService->database().replace(config);
}

void hmiios2014::syncWindowConfig()
{
    if (!m_configReady || m_syncingWindowConfig)
    {
        return;
    }

    m_syncingWindowConfig = true;
    const QRect savedGeometry = (isMaximized() || m_fullscreenRequested) ? normalGeometry() : geometry();
    updateConfigValue(QStringLiteral("app"), QStringLiteral("windowGeometry"),
                      QStringLiteral("%1,%2,%3,%4")
                          .arg(savedGeometry.x())
                          .arg(savedGeometry.y())
                          .arg(savedGeometry.width())
                          .arg(savedGeometry.height()));
    updateConfigValue(QStringLiteral("app"), QStringLiteral("maximized"),
                      isMaximized() ? QStringLiteral("true") : QStringLiteral("false"));
    updateConfigValue(QStringLiteral("app"), QStringLiteral("fullscreen"),
                      m_fullscreenRequested ? QStringLiteral("true") : QStringLiteral("false"));
    m_syncingWindowConfig = false;
}

void hmiios2014::setFullscreenRequested(bool fullscreen)
{
    m_fullscreenRequested = fullscreen;
    if (m_configReady)
    {
        updateConfigValue(QStringLiteral("app"), QStringLiteral("fullscreen"),
                          fullscreen ? QStringLiteral("true") : QStringLiteral("false"));
    }

    if (fullscreen)
    {
        showFullScreen();
    }
    else
    {
        showNormal();
    }
    emit fullscreenChanged();
    emit windowStateChanged();
}

void hmiios2014::minimizeWindow()
{
    showMinimized();
}

void hmiios2014::toggleMaximized()
{
    if (isMaximized())
    {
        showNormal();
    }
    else
    {
        showMaximized();
    }
}

void hmiios2014::startWindowMove()
{
    QWindow* handle = windowHandle();
    if (!handle || !handle->startSystemMove())
    {
        qWarning() << "Unable to start system window move";
    }
}

void hmiios2014::startWindowResize(int edges)
{
    QWindow* handle = windowHandle();
    if (!handle || !handle->startSystemResize(static_cast<Qt::Edges>(edges)))
    {
        qWarning() << "Unable to start system window resize";
    }
}

void hmiios2014::setVsyncEnabled(bool enabled)
{
    if (!m_tsd)
    {
        return;
    }

    updateConfigValue(QStringLiteral("display"), QStringLiteral("vsync"),
                      enabled ? QStringLiteral("true") : QStringLiteral("false"));
}

void hmiios2014::applyPresentationVsync()
{
    m_vsyncChangePending = false;
    const bool enabled = configValue(QStringLiteral("display"), QStringLiteral("vsync")) == QStringLiteral("true");
    if (m_tsd->vsyncEnabled() != enabled)
    {
        bool requested;
        {
            QScopedValueRollback<bool> syncingWindowConfig(m_syncingWindowConfig, true);
            requested = requestPresentationVsync(enabled);
        }
        if (!requested)
        {
            qWarning() << "Unable to recreate the presentation surface for the requested vsync setting";
            setStatusMessage(tr("Unable to apply the Vsync setting."));
            updateConfigValue(QStringLiteral("display"), QStringLiteral("vsync"),
                              m_tsd->vsyncEnabled() ? QStringLiteral("true") : QStringLiteral("false"));
            emit settingsChanged();
            return;
        }
        m_tsd->setVsyncEnabled(enabled);
    }
    emit settingsChanged();
}

void hmiios2014::applyConfigChange(AppConfig::Field field, const AppConfig::Data& config)
{
    if (!m_tsd)
    {
        return;
    }

    const QString value = AppConfig::fieldValue(field, config);
    switch (field)
    {
        case AppConfig::Field::CenterX:
        case AppConfig::Field::CenterY:
            m_tsd->setMapCenter(m_configService->value(QStringLiteral("camera"), QStringLiteral("centerX")).toFloat(),
                                m_configService->value(QStringLiteral("camera"), QStringLiteral("centerY")).toFloat());
            break;
        case AppConfig::Field::Scale: m_tsd->setScaleFactor(value.toFloat()); break;
        case AppConfig::Field::RotationAngle: m_tsd->setRotationAngle(value.toDouble()); break;
        case AppConfig::Field::DisplayMask: m_mapViewModel->setDisplayMask(value.toULongLong(nullptr, 0)); break;
        case AppConfig::Field::AutoZoom: m_mapViewModel->setAutoZoom(value == QStringLiteral("true")); break;
        case AppConfig::Field::AutoSwing: m_mapViewModel->setAutoSwing(value == QStringLiteral("true")); break;
        case AppConfig::Field::ShaderToys: m_mapViewModel->setShaderToys(value == QStringLiteral("true")); break;
        case AppConfig::Field::Vsync: {
            const bool enabled = value == QStringLiteral("true");
            if (!m_uiReady)
            {
                m_tsd->setVsyncEnabled(enabled);
                emit settingsChanged();
            }
            else if (!m_vsyncChangePending)
            {
                m_vsyncChangePending = true;
                QTimer::singleShot(0, this, &hmiios2014::applyPresentationVsync);
            }
            break;
        }
        case AppConfig::Field::MapOpMode:
            if (value.toInt() == static_cast<int>(OpenglWindow::EBL))
            {
                m_mapViewModel->setMapOperationMode(static_cast<int>(OpenglWindow::EBL));
            }
            else
            {
                m_mapViewModel->setMapOperationMode(static_cast<int>(OpenglWindow::PAN));
            }
            break;
        case AppConfig::Field::Fullscreen:
            if (m_syncingWindowConfig)
            {
                return;
            }
            m_fullscreenRequested = value == QStringLiteral("true");
            emit fullscreenChanged();
            if (m_fullscreenRequested)
            {
                QTimer::singleShot(0, this, [this] {
                    if (configValue(QStringLiteral("app"), QStringLiteral("fullscreen")) == QStringLiteral("true"))
                    {
                        showFullScreen();
                    }
                });
            }
            else if (isFullScreen())
            {
                showNormal();
            }
            break;
        case AppConfig::Field::Language:
            m_language = value;
            if (value == QStringLiteral("zh"))
            {
                switchTranslator(m_translatorChinese, QStringLiteral(":/hmiios2014/hmiios2014_zh.qm"));
            }
            else
            {
                switchTranslator(m_translatorDefault, QStringLiteral(":/hmiios2014/hmiios2014_en.qm"));
            }
            emit languageChanged();
            break;
        case AppConfig::Field::WindowGeometry:
            if (m_syncingWindowConfig)
            {
                return;
            }
            {
                const QStringList parts = value.split(QLatin1Char(','));
                if (parts.size() == 4)
                {
                    const QRect geometry(parts[0].toInt(), parts[1].toInt(), parts[2].toInt(), parts[3].toInt());
                    if (geometry.isValid())
                    {
                        setGeometry(geometry);
                    }
                }
            }
            break;
        case AppConfig::Field::Maximized:
            if (m_syncingWindowConfig)
            {
                return;
            }
            if (value == QStringLiteral("true"))
            {
                QTimer::singleShot(0, this, [this] {
                    if (configValue(QStringLiteral("app"), QStringLiteral("maximized")) == QStringLiteral("true"))
                    {
                        showMaximized();
                    }
                });
            }
            else if (isMaximized())
            {
                showNormal();
            }
            break;
        default: break;
    }
}

bool hmiios2014::loadConfig()
{
    if (!m_tsd)
    {
        return false;
    }

    if (m_configService->load())
    {
        return true;
    }

    // On first launch, publish the defaults generated from the source
    // config.json even though no persisted runtime file exists yet.
    for (AppConfig::Field field : AppConfig::fields())
    {
        applyConfigChange(field, m_configService->data());
    }
    return false;
}

void hmiios2014::saveConfig()
{
    if (!m_tsd)
    {
        return;
    }

    m_configService->database().replace(currentConfig());
    m_configService->save();
}

void hmiios2014::closeEvent(QCloseEvent* event)
{
    saveConfig();
    QMainWindow::closeEvent(event);
}

void hmiios2014::slot_setFps(int a_iFps)
{
    if (m_fps != a_iFps)
    {
        m_fps = a_iFps;
        emit fpsChanged();
    }
}

void hmiios2014::moveEvent(QMoveEvent* event)
{
    QMainWindow::moveEvent(event);
    syncWindowConfig();
}

void hmiios2014::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    syncWindowConfig();
}

void hmiios2014::exitApplication()
{
    close();
}

void hmiios2014::centerMap()
{
    if (m_tsd)
    {
        m_tsd->centerMap();
    }
}

bool hmiios2014::hasLayer(std::uint64_t mask, std::uint64_t layer)
{
    return (mask & layer) != 0;
}

int hmiios2014::displayGroupState(const QString& group) const
{
    using Layer = TSDWindow::DisplayMaskBits;
    Layer layer;
    if (group == QStringLiteral("land"))
        layer = TSDWindow::COASTAL;
    else if (group == QStringLiteral("waterArea"))
        layer = TSDWindow::WATER_AREA;
    else if (group == QStringLiteral("landUsage"))
        layer = TSDWindow::LAND_USAGE;
    else if (group == QStringLiteral("buildings"))
        layer = TSDWindow::BUILDING;
    else if (group == QStringLiteral("places"))
        layer = TSDWindow::PLACES;
    else if (group == QStringLiteral("motorWays"))
        layer = TSDWindow::MOTOR_WAYS;
    else if (group == QStringLiteral("railways"))
        layer = TSDWindow::MRT;
    else if (group == QStringLiteral("mainRoads"))
        layer = TSDWindow::MAIN_ROADS;
    else if (group == QStringLiteral("minorRoads"))
        layer = TSDWindow::MINOR_ROADS;
    else if (group == QStringLiteral("airWays"))
        layer = TSDWindow::AIR_WAYS;
    else if (group == QStringLiteral("amenities"))
        layer = TSDWindow::AMENITIES;
    else if (group == QStringLiteral("manMade"))
        layer = TSDWindow::MAN_MADE;
    else if (group == QStringLiteral("flights"))
        layer = TSDWindow::FLIGHTS;
    else if (group == QStringLiteral("busRoutes"))
        layer = TSDWindow::BUS_ROUTES;
    else if (group == QStringLiteral("busTracks"))
        layer = TSDWindow::BUS_TRACKS;
    else
    {
        qWarning().noquote() << "Unknown map display group:" << group;
        return Qt::Unchecked;
    }

    const std::uint64_t base = static_cast<std::uint64_t>(layer);
    const std::uint64_t mask = m_mapViewModel->displayMaskStorage();
    if (!hasLayer(mask, base))
    {
        return Qt::Unchecked;
    }
    return hasLayer(mask, base << 1) ? Qt::Checked : Qt::PartiallyChecked;
}

void hmiios2014::setLayerBits(std::uint64_t baseLayer, int checkState)
{
    const bool enabled = checkState != Qt::Unchecked;
    m_mapViewModel->setDisplayLayer(baseLayer, enabled);
    m_mapViewModel->setDisplayLayer(baseLayer << 1, checkState == Qt::Checked);
}

void hmiios2014::setDisplayGroup(const QString& group, int checkState)
{
    if (checkState < Qt::Unchecked || checkState > Qt::Checked)
    {
        qWarning() << "Invalid map display check state:" << checkState;
        return;
    }

    if (group == QStringLiteral("land"))
        setLayerBits(TSDWindow::COASTAL, checkState);
    else if (group == QStringLiteral("waterArea"))
        setLayerBits(TSDWindow::WATER_AREA, checkState);
    else if (group == QStringLiteral("landUsage"))
        setLayerBits(TSDWindow::LAND_USAGE, checkState);
    else if (group == QStringLiteral("buildings"))
        setLayerBits(TSDWindow::BUILDING, checkState);
    else if (group == QStringLiteral("places"))
        setLayerBits(TSDWindow::PLACES, checkState);
    else if (group == QStringLiteral("motorWays"))
        setLayerBits(TSDWindow::MOTOR_WAYS, checkState);
    else if (group == QStringLiteral("railways"))
    {
        setLayerBits(TSDWindow::MRT, checkState);
        setLayerBits(TSDWindow::MRT_POINT, checkState);
    }
    else if (group == QStringLiteral("mainRoads"))
        setLayerBits(TSDWindow::MAIN_ROADS, checkState);
    else if (group == QStringLiteral("minorRoads"))
        setLayerBits(TSDWindow::MINOR_ROADS, checkState);
    else if (group == QStringLiteral("airWays"))
        setLayerBits(TSDWindow::AIR_WAYS, checkState);
    else if (group == QStringLiteral("amenities"))
        setLayerBits(TSDWindow::AMENITIES, checkState);
    else if (group == QStringLiteral("manMade"))
        setLayerBits(TSDWindow::MAN_MADE, checkState);
    else if (group == QStringLiteral("flights"))
    {
        setLayerBits(TSDWindow::FLIGHTS, checkState);
        setLayerBits(TSDWindow::FLIGHT_TRAILS, checkState);
    }
    else if (group == QStringLiteral("busRoutes"))
    {
        setLayerBits(TSDWindow::BUS_ROUTES, checkState);
        setLayerBits(TSDWindow::BUS_ROUTES2, checkState);
        setLayerBits(TSDWindow::BUS_STOPS, checkState);
        setLayerBits(TSDWindow::BUS_STOPS2, checkState);
    }
    else if (group == QStringLiteral("busTracks"))
    {
        setLayerBits(TSDWindow::BUS_TRACKS, checkState);
        m_mapViewModel->setDisplayLayer(TSDWindow::BUS_TRACKS_WINDSHIELD, checkState != Qt::Unchecked);
    }
    else
    {
        qWarning().noquote() << "Unknown map display group:" << group;
        return;
    }

    updateConfigValue(QStringLiteral("display"), QStringLiteral("mask"),
                      QStringLiteral("0x%1").arg(m_mapViewModel->displayMask(), 16, 16, QLatin1Char('0')));
}

void hmiios2014::setStatusMessage(const QString& message)
{
    if (m_statusMessage != message)
    {
        m_statusMessage = message;
        emit statusMessageChanged();
    }

    if (message.isEmpty())
    {
        m_statusTimer->stop();
    }
    else
    {
        m_statusTimer->start(5000);
    }
}

QString hmiios2014::savedAccountKey() const
{
    QFile secretFile(QStringLiteral("datamall.secret"));
    if (!secretFile.exists())
    {
        return {};
    }
    if (!secretFile.open(QIODevice::ReadOnly))
    {
        qWarning().noquote() << "Unable to read DataMall key file:" << secretFile.errorString();
        return {};
    }

    const QByteArray encoded = secretFile.readAll().trimmed();
    const QString key = QString::fromUtf8(QByteArray::fromBase64(encoded)).trimmed();
    if (key.isEmpty() && !encoded.isEmpty())
    {
        qWarning() << "DataMall key file did not contain a valid key";
    }
    return key;
}

bool hmiios2014::saveAccountKey(const QString& accountKey)
{
    const QByteArray encoded = accountKey.trimmed().toUtf8().toBase64();
    if (encoded.isEmpty())
    {
        setStatusMessage(tr("Enter an account key to continue."));
        return false;
    }

    QSaveFile secretFile(QStringLiteral("datamall.secret"));
    if (!secretFile.open(QIODevice::WriteOnly))
    {
        qWarning().noquote() << "Unable to write DataMall key file:" << secretFile.errorString();
        setStatusMessage(tr("Unable to save the account key."));
        return false;
    }
    if (secretFile.write(encoded) != encoded.size() || !secretFile.commit())
    {
        qWarning().noquote() << "Unable to commit DataMall key file:" << secretFile.errorString();
        secretFile.cancelWriting();
        setStatusMessage(tr("Unable to save the account key."));
        return false;
    }
    return true;
}

bool hmiios2014::vsyncEnabled() const
{
    return m_tsd && m_tsd->vsyncEnabled();
}

void hmiios2014::switchTranslator(QTranslator& translator, const QString& filename)
{
    if (!translator.load(filename))
    {
        qWarning() << "Failed to load translation catalog" << filename;
        return;
    }

    qApp->removeTranslator(&m_translatorChinese);
    qApp->removeTranslator(&m_translatorDefault);
    if (!qApp->installTranslator(&translator))
    {
        qWarning() << "Failed to install translation catalog" << filename;
    }
}

void hmiios2014::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);

    if (event && event->type() == QEvent::WindowStateChange)
    {
        emit fullscreenChanged();
        emit windowStateChanged();
        syncWindowConfig();
    }
}
