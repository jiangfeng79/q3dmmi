#ifndef PRESENTATIONWINDOW_H
#define PRESENTATIONWINDOW_H

#include <QMainWindow>
#include <QPointer>

class QQuickView;

class PresentationWindow : public QMainWindow
{
    Q_OBJECT

public:
    using QMainWindow::QMainWindow;

protected:
    void setPresentationView(QQuickView* view);
    bool requestPresentationVsync(bool enabled);

private:
    QPointer<QQuickView> m_presentationView;
};

#endif
