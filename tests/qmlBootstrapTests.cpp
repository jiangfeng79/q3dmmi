#include <QColor>
#include <QDebug>
#include <QGuiApplication>
#include <QImageReader>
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
#include <QtCore/qtestsupport_core.h>
#include <qqml.h>

#include "MapViewModel.h"

class TestMapRenderer : public QQuickItem
{
    Q_OBJECT

public:
    explicit TestMapRenderer(QQuickItem* parent = nullptr) : QQuickItem(parent) {}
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
    Q_PROPERTY(QVariantList arrivals READ arrivals CONSTANT)
    Q_PROPERTY(QString currentStopCode READ currentStopCode CONSTANT)

public:
    QVariantList arrivals() const
    {
        const QVariantMap nextBus{{QStringLiteral("estimatedArrival"), QString()}};
        QVariantList result;
        for (int i = 0; i < 20; ++i)
        {
            result.append(QVariantMap{
                {QStringLiteral("serviceNo"), QString::number(10 + i)},
                {QStringLiteral("nextBus"), nextBus},
                {QStringLiteral("nextBus2"), nextBus},
                {QStringLiteral("nextBus3"), nextBus},
            });
        }
        return result;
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
    Q_PROPERTY(bool maximized READ maximized CONSTANT)
    Q_PROPERTY(bool vsyncEnabled READ vsyncEnabled NOTIFY settingsChanged)

public:
    QString statusMessage() const { return {}; }
    int fps() const { return 0; }
    bool fullscreen() const { return false; }
    bool maximized() const { return false; }
    bool vsyncEnabled() const { return m_vsyncEnabled; }
    QString lastDisplayGroup() const { return m_lastDisplayGroup; }
    int lastDisplayGroupState() const { return m_lastDisplayGroupState; }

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
    Q_INVOKABLE void setStatusMessage(const QString&) {}
    Q_INVOKABLE QString savedAccountKey() const { return {}; }
    Q_INVOKABLE bool saveAccountKey(const QString&) { return true; }

signals:
    void settingsChanged();

private:
    bool m_vsyncEnabled = true;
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

static int runBootstrapTests(int argc, char* argv[])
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

    qmlRegisterType<TestMapRenderer>("HMIIOS", 1, 0, "MapRenderer");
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
    };
    for (const QString& icon : toolbarIcons)
    {
        QImageReader reader(QStringLiteral(":/hmiios2014/toolbar/") + icon);
        if (!reader.canRead() || reader.size() != QSize(24, 24))
        {
            return 23;
        }
    }
    QQuickWindow window;
    window.resize(900, 600);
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
