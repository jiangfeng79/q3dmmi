#include "TSDMapItem.h"

#include <QCoreApplication>
#include <QHoverEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QSGNode>
#include <QQuickWindow>
#include <QWheelEvent>

#include "TSDWindow.h"

TSDMapItem::TSDMapItem(QQuickItem* parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setAcceptHoverEvents(true);
    setFlag(ItemIsFocusScope, true);
}

TSDWindow* TSDMapItem::renderer() const
{
    return m_renderer;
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

QSGNode* TSDMapItem::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*)
{
    if (!m_renderer || !window())
    {
        delete oldNode;
        return nullptr;
    }
    return m_renderer->updateSceneGraph(oldNode, QSizeF(width(), height()), window());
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
