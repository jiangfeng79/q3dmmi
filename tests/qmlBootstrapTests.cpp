#include <QColor>
#include <QGuiApplication>
#include <QMetaObject>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTranslator>
#include <QVariantList>
#include <QVariantMap>
#include <QUrl>

#include "MapViewModel.h"

class TestConfigService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap values READ values NOTIFY valuesChanged)

public:
    QVariantMap values() const
    {
        return {
            {QStringLiteral("app.language"), QStringLiteral("en")},
            {QStringLiteral("display.vsync"), QStringLiteral("true")},
        };
    }

    Q_INVOKABLE bool setValue(const QString&, const QString&, const QString&) { return true; }

signals:
    void valuesChanged();
};

class TestBusService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList arrivals READ arrivals CONSTANT)
    Q_PROPERTY(QString currentStopCode READ currentStopCode CONSTANT)

public:
    QVariantList arrivals() const
    {
        const QVariantMap nextBus{{QStringLiteral("estimatedArrival"), QString()}};
        return {QVariantMap{
            {QStringLiteral("serviceNo"), QStringLiteral("10")},
            {QStringLiteral("nextBus"), nextBus},
            {QStringLiteral("nextBus2"), nextBus},
            {QStringLiteral("nextBus3"), nextBus},
        }};
    }
    QString currentStopCode() const { return QStringLiteral("12345"); }

    Q_INVOKABLE void fetchBusRoute(const QString&, const QString&) {}
    Q_INVOKABLE void trackBusStop(const QString&, const QString&) {}
    Q_INVOKABLE void clearBusInfo() {}
};

class TestController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString statusMessage READ statusMessage CONSTANT)
    Q_PROPERTY(int fps READ fps CONSTANT)
    Q_PROPERTY(bool fullscreen READ fullscreen CONSTANT)
    Q_PROPERTY(bool vsyncEnabled READ vsyncEnabled CONSTANT)

public:
    QString statusMessage() const { return {}; }
    int fps() const { return 0; }
    bool fullscreen() const { return false; }
    bool vsyncEnabled() const { return true; }
    bool mapOverlaySuppressed() const { return m_mapOverlaySuppressed; }

    Q_INVOKABLE void setFullscreenRequested(bool) {}
    Q_INVOKABLE void setVsyncEnabled(bool) {}
    Q_INVOKABLE void setMapOverlaySuppressed(bool suppressed) { m_mapOverlaySuppressed = suppressed; }
    Q_INVOKABLE void exitApplication() {}
    Q_INVOKABLE void centerMap() {}
    Q_INVOKABLE int displayGroupState(const QString&) const { return Qt::Checked; }
    Q_INVOKABLE void setDisplayGroup(const QString&, int) {}
    Q_INVOKABLE void setStatusMessage(const QString&) {}
    Q_INVOKABLE QString savedAccountKey() const { return {}; }
    Q_INVOKABLE bool saveAccountKey(const QString&) { return true; }

private:
    bool m_mapOverlaySuppressed = false;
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

int main(int argc, char* argv[])
{
    QGuiApplication application(argc, argv);
    TestConfigService config;
    TestBusService buses;
    QObject flights;
    MapViewModel map;
    TestController controller;
    QTranslator translator;
    if (!translator.load(QStringLiteral(":/hmiios2014/hmiios2014_zh.qm")))
    {
        return 1;
    }
    application.installTranslator(&translator);

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("appConfig"), &config);
    engine.rootContext()->setContextProperty(QStringLiteral("busInfo"), &buses);
    engine.rootContext()->setContextProperty(QStringLiteral("flightTracking"), &flights);
    engine.rootContext()->setContextProperty(QStringLiteral("mapViewModel"), &map);
    engine.rootContext()->setContextProperty(QStringLiteral("controller"), &controller);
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
    auto* rootItem = qobject_cast<QQuickItem*>(root);
    if (!rootItem)
    {
        return 7;
    }
    QQuickWindow window;
    window.resize(900, 600);
    rootItem->setParentItem(window.contentItem());
    rootItem->setWidth(900);
    rootItem->setHeight(600);
    window.show();
    QCoreApplication::processEvents();

    QObject* windowMenu = root->findChild<QObject*>(QStringLiteral("windowMenu"));
    if (!windowMenu || windowMenu->property("title").toString() != QStringLiteral("窗口"))
    {
        return 4;
    }
    const QColor menuTextColor = QQmlProperty(windowMenu, QStringLiteral("palette.windowText"))
                                     .read().value<QColor>();
    if (menuTextColor.lightness() < 150)
    {
        return 6;
    }

    QObject* busRequestDialog = root->findChild<QObject*>(QStringLiteral("busRequestDialog"));
    QObject* requestSubmitButton = root->findChild<QObject*>(QStringLiteral("requestSubmitButton"));
    if (!busRequestDialog || !requestSubmitButton ||
        !QMetaObject::invokeMethod(windowMenu, "aboutToShow") ||
        !controller.mapOverlaySuppressed() ||
        !QMetaObject::invokeMethod(busRequestDialog, "aboutToShow") ||
        !QMetaObject::invokeMethod(windowMenu, "closed") ||
        !controller.mapOverlaySuppressed() ||
        !QMetaObject::invokeMethod(busRequestDialog, "closed") ||
        controller.mapOverlaySuppressed())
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

    return 0;
}

#include "qmlBootstrapTests.moc"
