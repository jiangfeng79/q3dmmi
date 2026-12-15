#include "FlightTrackingService.h"

#include <QDebug>
#include <QVariantMap>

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

QVariantList FlightTrackingService::aircraft() const
{
    QVariantList result;
    result.reserve(m_trackingTable.size());
    for (auto it = m_trackingTable.cbegin(); it != m_trackingTable.cend(); ++it)
    {
        const TrackedAircraft& tracked = it.value();
        QVariantMap item;
        item.insert(QStringLiteral("hex"), tracked.latest.hex);
        item.insert(QStringLiteral("callsign"), tracked.latest.callsign);
        item.insert(QStringLiteral("type"), tracked.latest.type);
        item.insert(QStringLiteral("latitude"), tracked.latest.lat);
        item.insert(QStringLiteral("longitude"), tracked.latest.lon);
        item.insert(QStringLiteral("altitude"), tracked.latest.altBaro);
        item.insert(QStringLiteral("groundSpeed"), tracked.latest.groundSpeed);
        result.append(item);
    }
    return result;
}

void FlightTrackingService::onTrackingTableUpdated(const TrackingTable& table)
{
    m_trackingTable = table;
    emit trackingTableChanged();
}
