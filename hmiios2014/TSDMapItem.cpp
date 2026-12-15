#include "TSDMapItem.h"

#include <QCoreApplication>
#include <QHoverEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFramebufferObjectFormat>
#include <QQuickOpenGLUtils>
#include <QQuickWindow>
#include <QSurfaceFormat>
#include <QWheelEvent>

#include "OpenglWindow.h"
#include "TSDWindow.h"

namespace
{
class TSDFramebufferRenderer final : public QQuickFramebufferObject::Renderer
{
public:
    void synchronize(QQuickFramebufferObject* item) override
    {
        auto* mapItem = static_cast<TSDMapItem*>(item);
        m_renderer = mapItem->renderer();
        m_size = QSize(qRound(mapItem->width()), qRound(mapItem->height()));
        m_devicePixelRatio = mapItem->window() ? mapItem->window()->effectiveDevicePixelRatio() : 1.0;
    }

    void render() override
    {
        if (m_renderer)
        {
            m_renderer->renderSceneGraph(m_size, m_devicePixelRatio);
        }
        QQuickOpenGLUtils::resetOpenGLState();
    }

protected:
    QOpenGLFramebufferObject* createFramebufferObject(const QSize& size) override
    {
        QOpenGLFramebufferObjectFormat format;
        format.setAttachment(QOpenGLFramebufferObject::CombinedDepthStencil);
        format.setSamples(QSurfaceFormat::defaultFormat().samples());
        return new QOpenGLFramebufferObject(size, format);
    }

private:
    QPointer<TSDWindow> m_renderer;
    QSize m_size;
    qreal m_devicePixelRatio = 1.0;
};
}

TSDMapItem::TSDMapItem(QQuickItem* parent)
    : QQuickFramebufferObject(parent)
{
    setMirrorVertically(true);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setAcceptHoverEvents(true);
    setFlag(ItemIsFocusScope, true);
    connect(this, &QQuickItem::windowChanged, this, &TSDMapItem::setQuickWindow);
}

QQuickFramebufferObject::Renderer* TSDMapItem::createRenderer() const
{
    return new TSDFramebufferRenderer;
}

void TSDMapItem::setRenderer(TSDWindow* renderer)
{
    if (m_renderer == renderer)
    {
        return;
    }

    if (m_renderer)
    {
        disconnect(m_renderer, nullptr, this, nullptr);
    }
    m_renderer = renderer;
    if (m_renderer)
    {
        connect(m_renderer, &OpenglWindow::renderRequested, this, [this] { update(); }, Qt::QueuedConnection);
    }
    update();
}

void TSDMapItem::setQuickWindow(QQuickWindow* window)
{
    if (m_connectedWindow)
    {
        disconnect(m_connectedWindow, &QQuickWindow::sceneGraphInvalidated, this, nullptr);
    }
    m_connectedWindow = window;
    if (m_connectedWindow)
    {
        connect(m_connectedWindow, &QQuickWindow::sceneGraphInvalidated, this, [this] {
            if (m_renderer)
            {
                m_renderer->releaseSceneGraphResources();
            }
        }, Qt::DirectConnection);
    }
}

void TSDMapItem::hoverMoveEvent(QHoverEvent* event)
{
    if (m_renderer)
    {
        QMouseEvent mouseEvent(QEvent::MouseMove, event->position(), event->position(), Qt::NoButton,
                               Qt::NoButton, event->modifiers());
        QCoreApplication::sendEvent(m_renderer, &mouseEvent);
    }
    event->accept();
}

void TSDMapItem::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_F)
    {
        emit fullscreenToggleRequested();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Escape)
    {
        emit closeRequested();
        event->accept();
        return;
    }
    if (m_renderer && event->key() >= Qt::Key_0 && event->key() <= Qt::Key_9)
    {
        QCoreApplication::sendEvent(m_renderer, event);
        event->accept();
        return;
    }
    QQuickItem::keyPressEvent(event);
}

void TSDMapItem::mouseMoveEvent(QMouseEvent* event)
{
    if (m_renderer)
    {
        QCoreApplication::sendEvent(m_renderer, event);
    }
    event->accept();
}

void TSDMapItem::mousePressEvent(QMouseEvent* event)
{
    forceActiveFocus();
    if (m_renderer)
    {
        QCoreApplication::sendEvent(m_renderer, event);
    }
    event->accept();
}

void TSDMapItem::mouseReleaseEvent(QMouseEvent* event)
{
    if (m_renderer)
    {
        QCoreApplication::sendEvent(m_renderer, event);
    }
    event->accept();
}

void TSDMapItem::wheelEvent(QWheelEvent* event)
{
    if (m_renderer)
    {
        QCoreApplication::sendEvent(m_renderer, event);
    }
    event->accept();
}
