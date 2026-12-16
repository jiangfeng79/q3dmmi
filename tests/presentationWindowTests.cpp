#include "PresentationWindow.h"

#include <QApplication>
#include <QEventLoop>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QSurfaceFormat>
#include <QTimer>
#include <QWindow>

class TestWindow : public PresentationWindow
{
public:
    using PresentationWindow::requestPresentationVsync;
    using PresentationWindow::setPresentationView;
};

static void processFrames()
{
    QEventLoop loop;
    QTimer::singleShot(300, &loop, &QEventLoop::quit);
    loop.exec();
}

int main(int argc, char** argv)
{
    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    QSurfaceFormat::setDefaultFormat(format);
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);

    QQmlEngine engine;
    TestWindow window;
    auto* quick = new QQuickView(&engine, nullptr);
    window.setPresentationView(quick);
    if (!window.requestPresentationVsync(false) ||
        quick->requestedFormat().swapInterval() != 0)
    {
        return 1;
    }

    auto* component = new QQmlComponent(&engine, quick);
    component->setData("import QtQuick\nimport QtQuick.Controls\n"
                       "Rectangle { color: 'red'; property alias popupVisible: popup.visible; "
                       "Popup { id: popup; visible: true } }", QUrl());
    QObject* root = component->create();
    if (!root)
    {
        qCritical() << component->errors();
        return 2;
    }
    quick->setContent(QUrl(), component, root);
    quick->setResizeMode(QQuickView::SizeRootObjectToView);
    window.setCentralWidget(QWidget::createWindowContainer(quick, &window));
    window.resize(320, 200);
    int swaps = 0;
    QObject::connect(quick, &QQuickWindow::frameSwapped, &window, [&swaps] { ++swaps; });
    window.show();
    processFrames();
    if (swaps == 0)
    {
        return 7;
    }
    const QRect geometry = window.geometry();
    if (!quick->handle() || quick->requestedFormat().swapInterval() != 0)
    {
        return 3;
    }

    for (bool enabled : {true, false})
    {
        const int previousSwaps = swaps;
        if (!window.requestPresentationVsync(enabled))
        {
            return 4;
        }
        processFrames();
        if (!window.isVisible() || window.geometry() != geometry || !quick->handle() || swaps <= previousSwaps ||
            quick->requestedFormat().swapInterval() != (enabled ? 1 : 0) ||
            QSurfaceFormat::defaultFormat().swapInterval() != format.swapInterval() || quick->rootObject() != root ||
            !root->property("popupVisible").toBool() || root->property("color").value<QColor>() != QColor(Qt::red))
        {
            return 5;
        }
    }

    window.hide();
    if (!window.requestPresentationVsync(true) || window.isVisible() ||
        !quick->handle() || quick->requestedFormat().swapInterval() != 1)
    {
        return 6;
    }
    return 0;
}
