#include "OpenglWindow.h"

#include <QGuiApplication>

class TestWindow : public OpenglWindow
{
public:
    void setFrameCount(int count) { m_fpsCounter = count; }
};

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    TestWindow window;
    int reported = -1;
    QObject::connect(&window, &OpenglWindow::signal_setFps, &window, [&reported](int fps) { reported = fps; });
    window.setFrameCount(50);
    window.calculateFPS();
    if (reported != 50)
    {
        return 6;
    }
    window.calculateFPS();
    if (reported != 0)
    {
        return 7;
    }
    if (!window.vsyncEnabled())
    {
        return 1;
    }
    window.setVsyncEnabled(false);
    if (window.vsyncEnabled())
    {
        return 2;
    }
    window.setVsyncEnabled(true);
    if (!window.vsyncEnabled())
    {
        return 3;
    }
    window.toggleVsync();
    if (window.vsyncEnabled())
    {
        return 4;
    }
    window.toggleVsync();
    return window.vsyncEnabled() ? 0 : 5;
}
