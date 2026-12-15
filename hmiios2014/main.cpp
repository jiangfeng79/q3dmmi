#include <QSplashScreen>
#include <QStyleFactory>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QSurfaceFormat>
#include <QUrl>
#include <QFont>
#include <QtCore/QDebug>
#include <QtWidgets/QApplication>

#include "TSDWindow.h"
#include "hmiios2014.h"

hmiios2014* G_P_MAINWINDOW;
int main(int argc, char* argv[])
{
    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setVersion(3, 3);
    format.setSamples(4);
    format.setDepthBufferSize(24);
    format.setStencilBufferSize(8);
    QSurfaceFormat::setDefaultFormat(format);

    QApplication a(argc, argv);
    // Set a modern CJK font stack
    QFont font("Microsoft YaHei UI", 10);
    
    // Disable hinting so DirectWrite uses subpixel antialiasing/grayscale instead of pixel snapping
    font.setHintingPreference(QFont::PreferNoHinting);
    font.setStyleStrategy(QFont::PreferAntialias);
    a.setFont(font);

    hmiios2014 w;
    QQmlApplicationEngine qmlEngine;
    qmlEngine.rootContext()->setContextProperty(QStringLiteral("appConfig"), w.appConfigService());
    qmlEngine.rootContext()->setContextProperty(QStringLiteral("busInfo"), w.busInfoService());
    qmlEngine.rootContext()->setContextProperty(QStringLiteral("flightTracking"), w.flightTrackingService());
    qmlEngine.rootContext()->setContextProperty(QStringLiteral("mapViewModel"), w.mapViewModel());
    qmlEngine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (qmlEngine.rootObjects().isEmpty())
    {
        qCritical() << "Failed to load the QML bootstrap";
        return 1;
    }

    w.show();
    return a.exec();
}
