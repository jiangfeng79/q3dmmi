#include "FlightTrackingService.h"

#include <QDebug>

FlightTrackingService::FlightTrackingService(QObject* parent)
    : QObject(parent), m_worker(std::make_unique<WorkerEntryImpl<TrackerWorker>>(this))
{
    auto* worker = m_worker->typedWorker();
    connect(m_worker->thread(), &QThread::started, worker, [worker] {
        worker->start(1.3644, 103.9915, 60);
    });
    connect(worker, &TrackerWorker::trackingTableUpdated, this, &FlightTrackingService::onTrackingTableUpdated,
            Qt::QueuedConnection);
    connect(worker, &TrackerWorker::fetchFailed, [](const QString& error) {
        qWarning().noquote() << "Flight fetch failed:" << error;
    });
}

FlightTrackingService::~FlightTrackingService()
{
    m_worker->stop();
    m_worker->thread()->quit();
    m_worker->thread()->wait();
}

void FlightTrackingService::start()
{
    if (!m_worker->thread()->isRunning())
    {
        m_worker->thread()->start();
    }
}

void FlightTrackingService::onTrackingTableUpdated(const TrackingTable& table)
{
    m_trackingTable = table;
    emit trackingTableChanged();
}
