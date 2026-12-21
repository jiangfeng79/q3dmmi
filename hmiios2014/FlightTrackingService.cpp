#include "FlightTrackingService.h"

#include <QDebug>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <numbers>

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
        double heading = tracked.latest.track;
        if (!std::isfinite(heading))
        {
            heading = 0;
            for (qsizetype i = tracked.history.size() - 1; i > 0; --i)
            {
                const auto& from = tracked.history[i - 1];
                const auto& to = tracked.history[i];
                const double north = to.lat - from.lat;
                const double east = (to.lon - from.lon) * std::cos(from.lat * std::numbers::pi / 180.0);
                if (std::hypot(north, east) > 1e-9)
                {
                    heading = std::atan2(east, north) * 180.0 / std::numbers::pi;
                    break;
                }
            }
        }
        item.insert(QStringLiteral("heading"), std::fmod(std::fmod(heading, 360.0) + 360.0, 360.0));
        QVariantList history;
        const qsizetype start = std::max(qsizetype(0), tracked.history.size() - 90);
        history.reserve(tracked.history.size() - start);
        for (qsizetype i = start; i < tracked.history.size(); ++i)
        {
            const auto& sample = tracked.history[i];
            history.append(QVariantMap{{QStringLiteral("latitude"), sample.lat},
                                       {QStringLiteral("longitude"), sample.lon},
                                       {QStringLiteral("altitude"), sample.altBaro}});
        }
        item.insert(QStringLiteral("history"), history);
        result.append(item);
    }
    return result;
}

void FlightTrackingService::onTrackingTableUpdated(const TrackingTable& table)
{
    m_trackingTable = table;
    emit trackingTableChanged();
}
