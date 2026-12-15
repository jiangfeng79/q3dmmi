#include "hmiios2014.h"

#include <QCloseEvent>
#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QKeyEvent>
#include <QMoveEvent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWidget>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QSaveFile>
#include <QSurfaceFormat>
#include <QTimer>
#include <QUrl>
#include <QWindow>

#include <limits>

#include "TSDWindow.h"

hmiios2014::hmiios2014(QQmlEngine* qmlEngine, QWidget* parent)
    : QMainWindow(parent),
      m_busInfoService(new BusInfoService(this)),
      m_flightTrackingService(new FlightTrackingService(this)),
      m_mapViewModel(std::make_shared<MapViewModel>()),
      m_configService(new AppConfigService(this)),
      m_qmlEngine(qmlEngine)
{
    resize(1280, 800);
    setWindowTitle(tr("HMIIOS"));
    if (!m_qmlEngine)
    {
        qCritical() << "A QML engine is required to create the main interface";
        return;
    }

    m_qmlWidget = new QQuickWidget(m_qmlEngine, this);
    m_qmlWidget->setResizeMode(QQuickWidget::SizeRootObjectToView);
    m_qmlWidget->setClearColor(QColor(QStringLiteral("#101820")));
    m_qmlWidget->rootContext()->setContextProperty(QStringLiteral("appConfig"), m_configService);
    m_qmlWidget->rootContext()->setContextProperty(QStringLiteral("busInfo"), m_busInfoService);
    m_qmlWidget->rootContext()->setContextProperty(QStringLiteral("flightTracking"), m_flightTrackingService);
    m_qmlWidget->rootContext()->setContextProperty(QStringLiteral("mapViewModel"), m_mapViewModel.get());
    m_qmlWidget->rootContext()->setContextProperty(QStringLiteral("controller"), this);
    m_qmlWidget->setSource(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (m_qmlWidget->status() == QQuickWidget::Error || !m_qmlWidget->rootObject())
    {
        for (const QQmlError& error : m_qmlWidget->errors())
        {
            qCritical().noquote() << error.toString();
        }
        return;
    }

    setCentralWidget(m_qmlWidget);
    m_mapViewport = m_qmlWidget->rootObject()->findChild<QQuickItem*>(QStringLiteral("mapViewport"));
    if (!m_mapViewport)
    {
        qCritical() << "QML main view is missing the map viewport";
        return;
    }

    QSurfaceFormat format = QSurfaceFormat::defaultFormat();
    m_tsd = new TSDWindow(m_busInfoService, m_flightTrackingService, m_mapViewModel);
    m_tsd->setFormat(format);
    m_tsd->setAnimating(true);
    m_tsdContainer = QWidget::createWindowContainer(m_tsd, m_qmlWidget);
    m_tsdContainer->setFocusPolicy(Qt::StrongFocus);
    m_tsdContainer->installEventFilter(this);
    connect(m_mapViewport, &QQuickItem::xChanged, this, &hmiios2014::updateTsdGeometry);
    connect(m_mapViewport, &QQuickItem::yChanged, this, &hmiios2014::updateTsdGeometry);
    connect(m_mapViewport, &QQuickItem::widthChanged, this, &hmiios2014::updateTsdGeometry);
    connect(m_mapViewport, &QQuickItem::heightChanged, this, &hmiios2014::updateTsdGeometry);
    connect(m_mapViewport, &QQuickItem::visibleChanged, this, &hmiios2014::updateTsdGeometry);
    connect(m_qmlWidget, &QQuickWidget::statusChanged, this, [this] { updateTsdGeometry(); });
    QTimer::singleShot(0, this, &hmiios2014::updateTsdGeometry);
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
    delete m_qmlWidget;
    m_qmlWidget = nullptr;
    if (m_qmlEngine)
    {
        QQmlContext* context = m_qmlEngine->rootContext();
        context->setContextProperty(QStringLiteral("appConfig"), static_cast<QObject*>(nullptr));
        context->setContextProperty(QStringLiteral("busInfo"), static_cast<QObject*>(nullptr));
        context->setContextProperty(QStringLiteral("flightTracking"), static_cast<QObject*>(nullptr));
        context->setContextProperty(QStringLiteral("mapViewModel"), static_cast<QObject*>(nullptr));
        context->setContextProperty(QStringLiteral("controller"), static_cast<QObject*>(nullptr));
    }
    m_tsd = nullptr;
    m_tsdContainer = nullptr;
    m_mapViewport = nullptr;
}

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
    setValue(QStringLiteral("display"), QStringLiteral("vsync"), m_tsd->vsyncEnabled() ? QStringLiteral("true") : QStringLiteral("false"));
    setValue(QStringLiteral("display"), QStringLiteral("mapOpMode"),
             QString::number(m_mapViewModel->mapOperationMode()));
    setValue(QStringLiteral("app"), QStringLiteral("language"), m_language);
    if (m_fullscreenRequested)
    {
        const QRect savedGeometry = normalGeometry();
        setValue(QStringLiteral("app"), QStringLiteral("windowGeometry"),
                 QStringLiteral("%1,%2,%3,%4")
                     .arg(savedGeometry.x()).arg(savedGeometry.y()).arg(savedGeometry.width()).arg(savedGeometry.height()));
        setValue(QStringLiteral("app"), QStringLiteral("maximized"), QStringLiteral("false"));
        setValue(QStringLiteral("app"), QStringLiteral("fullscreen"), QStringLiteral("true"));
    }
    else
    {
        const QRect savedGeometry = isMaximized() ? normalGeometry() : geometry();
        setValue(QStringLiteral("app"), QStringLiteral("windowGeometry"),
                 QStringLiteral("%1,%2,%3,%4")
                     .arg(savedGeometry.x()).arg(savedGeometry.y()).arg(savedGeometry.width()).arg(savedGeometry.height()));
        setValue(QStringLiteral("app"), QStringLiteral("maximized"), isMaximized() ? QStringLiteral("true") : QStringLiteral("false"));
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
            AppConfig::setFieldValue(config, field, QString::number(m_tsd->mapCenterX(), 'g', std::numeric_limits<float>::max_digits10));
            break;
        case AppConfig::Field::CenterY:
            AppConfig::setFieldValue(config, field, QString::number(m_tsd->mapCenterY(), 'g', std::numeric_limits<float>::max_digits10));
            break;
        case AppConfig::Field::Scale:
            AppConfig::setFieldValue(config, field, QString::number(m_tsd->scaleFactor(), 'g', std::numeric_limits<float>::max_digits10));
            break;
        case AppConfig::Field::RotationAngle:
            AppConfig::setFieldValue(config, field, QString::number(m_tsd->rotationAngle(), 'g', std::numeric_limits<double>::max_digits10));
            break;
        default:
            break;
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
                          .arg(savedGeometry.x()).arg(savedGeometry.y())
                          .arg(savedGeometry.width()).arg(savedGeometry.height()));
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
}

void hmiios2014::setVsyncEnabled(bool enabled)
{
    if (!m_tsd)
    {
        return;
    }

    if (m_tsd->vsyncEnabled() != enabled)
    {
        m_tsd->toggleVsync();
    }
    updateConfigValue(QStringLiteral("display"), QStringLiteral("vsync"),
                      enabled ? QStringLiteral("true") : QStringLiteral("false"));
}

void hmiios2014::setMapOverlaySuppressed(bool suppressed)
{
    if (m_mapOverlaySuppressed == suppressed)
    {
        return;
    }

    m_mapOverlaySuppressed = suppressed;
    updateTsdGeometry();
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
    case AppConfig::Field::Scale:
        m_tsd->setScaleFactor(value.toFloat());
        break;
    case AppConfig::Field::RotationAngle:
        m_tsd->setRotationAngle(value.toDouble());
        break;
    case AppConfig::Field::DisplayMask:
        m_mapViewModel->setDisplayMask(value.toULongLong(nullptr, 0));
        break;
    case AppConfig::Field::AutoZoom:
        m_mapViewModel->setAutoZoom(value == QStringLiteral("true"));
        break;
    case AppConfig::Field::AutoSwing:
        m_mapViewModel->setAutoSwing(value == QStringLiteral("true"));
        break;
    case AppConfig::Field::ShaderToys:
        m_mapViewModel->setShaderToys(value == QStringLiteral("true"));
        break;
    case AppConfig::Field::Vsync:
    {
        const bool enabled = value == QStringLiteral("true");
        m_tsd->setVsyncEnabled(enabled);
        emit settingsChanged();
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
                if (configValue(QStringLiteral("app"), QStringLiteral("fullscreen")) ==
                    QStringLiteral("true"))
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
                if (configValue(QStringLiteral("app"), QStringLiteral("maximized")) ==
                    QStringLiteral("true"))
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
    default:
        break;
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

bool hmiios2014::forwardTsdKeyEvent(QEvent* event)
{
    if (!m_tsd)
    {
        return false;
    }

    if (event->type() == QEvent::KeyPress)
    {
        const auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_F)
        {
            setFullscreenRequested(!m_fullscreenRequested);
            event->accept();
            return true;
        }
        if (keyEvent->key() == Qt::Key_Escape && m_fullscreenRequested)
        {
            setFullscreenRequested(false);
            event->accept();
            return true;
        }
    }

    QCoreApplication::sendEvent(m_tsd, event);
    return event->isAccepted();
}

bool hmiios2014::eventFilter(QObject* obj, QEvent* ev)
{
    if (obj == m_tsdContainer && (ev->type() == QEvent::KeyPress || ev->type() == QEvent::KeyRelease))
    {
        return forwardTsdKeyEvent(ev);
    }

    return QMainWindow::eventFilter(obj, ev);
}

void hmiios2014::keyPressEvent(QKeyEvent* event)
{
    if (forwardTsdKeyEvent(event))
    {
        return;
    }

    QMainWindow::keyPressEvent(event);
}

void hmiios2014::keyReleaseEvent(QKeyEvent* event)
{
    if (forwardTsdKeyEvent(event))
    {
        return;
    }

    QMainWindow::keyReleaseEvent(event);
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
    if (group == QStringLiteral("land")) layer = TSDWindow::COASTAL;
    else if (group == QStringLiteral("waterArea")) layer = TSDWindow::WATER_AREA;
    else if (group == QStringLiteral("landUsage")) layer = TSDWindow::LAND_USAGE;
    else if (group == QStringLiteral("buildings")) layer = TSDWindow::BUILDING;
    else if (group == QStringLiteral("places")) layer = TSDWindow::PLACES;
    else if (group == QStringLiteral("motorWays")) layer = TSDWindow::MOTOR_WAYS;
    else if (group == QStringLiteral("railways")) layer = TSDWindow::MRT;
    else if (group == QStringLiteral("mainRoads")) layer = TSDWindow::MAIN_ROADS;
    else if (group == QStringLiteral("minorRoads")) layer = TSDWindow::MINOR_ROADS;
    else if (group == QStringLiteral("airWays")) layer = TSDWindow::AIR_WAYS;
    else if (group == QStringLiteral("amenities")) layer = TSDWindow::AMENITIES;
    else if (group == QStringLiteral("manMade")) layer = TSDWindow::MAN_MADE;
    else if (group == QStringLiteral("flights")) layer = TSDWindow::FLIGHTS;
    else if (group == QStringLiteral("busRoutes")) layer = TSDWindow::BUS_ROUTES;
    else if (group == QStringLiteral("busTracks")) layer = TSDWindow::BUS_TRACKS;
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

    if (group == QStringLiteral("land")) setLayerBits(TSDWindow::COASTAL, checkState);
    else if (group == QStringLiteral("waterArea")) setLayerBits(TSDWindow::WATER_AREA, checkState);
    else if (group == QStringLiteral("landUsage")) setLayerBits(TSDWindow::LAND_USAGE, checkState);
    else if (group == QStringLiteral("buildings")) setLayerBits(TSDWindow::BUILDING, checkState);
    else if (group == QStringLiteral("places")) setLayerBits(TSDWindow::PLACES, checkState);
    else if (group == QStringLiteral("motorWays")) setLayerBits(TSDWindow::MOTOR_WAYS, checkState);
    else if (group == QStringLiteral("railways"))
    {
        setLayerBits(TSDWindow::MRT, checkState);
        setLayerBits(TSDWindow::MRT_POINT, checkState);
    }
    else if (group == QStringLiteral("mainRoads")) setLayerBits(TSDWindow::MAIN_ROADS, checkState);
    else if (group == QStringLiteral("minorRoads")) setLayerBits(TSDWindow::MINOR_ROADS, checkState);
    else if (group == QStringLiteral("airWays")) setLayerBits(TSDWindow::AIR_WAYS, checkState);
    else if (group == QStringLiteral("amenities")) setLayerBits(TSDWindow::AMENITIES, checkState);
    else if (group == QStringLiteral("manMade")) setLayerBits(TSDWindow::MAN_MADE, checkState);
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

void hmiios2014::updateTsdGeometry()
{
    if (!m_tsdContainer || !m_mapViewport || !m_qmlWidget)
    {
        return;
    }

    QQuickItem* rootItem = m_qmlWidget->rootObject();
    const QPointF topLeft = m_mapViewport->mapToItem(rootItem, QPointF(0, 0));
    const QRect geometry(qRound(topLeft.x()), qRound(topLeft.y()), qRound(m_mapViewport->width()),
                         qRound(m_mapViewport->height()));
    m_tsdContainer->setGeometry(geometry);
    m_tsdContainer->setVisible(m_mapViewport->isVisible() && geometry.isValid() && !m_mapOverlaySuppressed);
    m_tsdContainer->raise();
}

void hmiios2014::switchTranslator(QTranslator& translator, const QString& filename)
{
    // remove the old translator
    qApp->removeTranslator(&translator);

    // load the new translator
    if (translator.load(filename))
    {
        qApp->installTranslator(&translator);
    }
}

void hmiios2014::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);

    if (event && event->type() == QEvent::WindowStateChange)
    {
        emit fullscreenChanged();
        syncWindowConfig();
    }
}
