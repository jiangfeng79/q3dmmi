#include <QStyleFactory>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QSurfaceFormat>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QUrl>
#include <QFont>
#include <QtCore/QDebug>
#include <QtWidgets/QApplication>

#include "TSDWindow.h"
#include "hmiios2014.h"

hmiios2014* G_P_MAINWINDOW;
int main(int argc, char* argv[])
{
    // The map renderer shares mutable state with the GUI thread.
    qputenv("QSG_RENDER_LOOP", "basic");
    if (!qEnvironmentVariableIsSet("QT_QPA_UPDATE_IDLE_TIME"))
        qputenv("QT_QPA_UPDATE_IDLE_TIME", "0");
    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setVersion(3, 3);
    format.setSamples(4);
    format.setDepthBufferSize(24);
    format.setStencilBufferSize(8);
    QSurfaceFormat::setDefaultFormat(format);

    QApplication a(argc, argv);
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    // Set a modern CJK font stack
    QFont font("Microsoft YaHei UI", 10);
    
    // Disable hinting so DirectWrite uses subpixel antialiasing/grayscale instead of pixel snapping
    font.setHintingPreference(QFont::PreferNoHinting);
    font.setStyleStrategy(QFont::PreferAntialias);
    a.setFont(font);

    QQmlApplicationEngine qmlEngine;
    hmiios2014 w(&qmlEngine);
    if (!w.uiReady())
    {
        return 1;
    }

    w.show();
    return a.exec();
}
