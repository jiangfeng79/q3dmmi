#include "PresentationWindow.h"

#include <QDebug>
#include <QQuickView>
#include <QSurfaceFormat>

void PresentationWindow::setPresentationView(QQuickView* view)
{
    m_presentationView = view;
}

bool PresentationWindow::requestPresentationVsync(bool enabled)
{
    if (!m_presentationView)
    {
        return false;
    }

    const QSurfaceFormat previousFormat = m_presentationView->requestedFormat();
    QSurfaceFormat requestedFormat = previousFormat;
    requestedFormat.setSwapInterval(enabled ? 1 : 0);
    const bool hadSurface = m_presentationView->handle();
    const bool wasVisible = m_presentationView->isVisible();
    const bool wasActive = m_presentationView->isActive();
    if (hadSurface)
    {
        m_presentationView->hide();
        m_presentationView->destroy();
    }
    m_presentationView->setFormat(requestedFormat);
    if (!hadSurface)
    {
        return true;
    }
    m_presentationView->create();
    const bool created = m_presentationView->handle() &&
                         m_presentationView->requestedFormat().swapInterval() == requestedFormat.swapInterval();
    if (!created)
    {
        m_presentationView->destroy();
        m_presentationView->setFormat(previousFormat);
        m_presentationView->create();
        if (!m_presentationView->handle())
        {
            qCritical() << "Unable to restore the previous presentation surface";
        }
    }
    if (wasVisible)
    {
        m_presentationView->show();
        if (wasActive)
        {
            m_presentationView->requestActivate();
        }
    }
    return created;
}
