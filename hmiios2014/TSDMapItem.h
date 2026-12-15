#ifndef TSDMAPITEM_H
#define TSDMAPITEM_H

#include <QPointer>
#include <QQuickFramebufferObject>

#include "TSDWindow.h"

class QHoverEvent;
class QKeyEvent;
class QMouseEvent;
class QWheelEvent;

class TSDMapItem : public QQuickFramebufferObject
{
    Q_OBJECT

public:
    explicit TSDMapItem(QQuickItem* parent = nullptr);
    Renderer* createRenderer() const override;
    void setRenderer(TSDWindow* renderer);
    TSDWindow* renderer() const { return m_renderer; }

protected:
    void hoverMoveEvent(QHoverEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

signals:
    void fullscreenToggleRequested();
    void closeRequested();

private:
    QPointer<TSDWindow> m_renderer;
    QPointer<QQuickWindow> m_connectedWindow;

    void setQuickWindow(QQuickWindow* window);
};

#endif
