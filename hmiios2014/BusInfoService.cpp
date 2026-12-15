#include "BusInfoService.h"

#include <QDebug>
#include <QMetaObject>

BusInfoService::BusInfoService(QObject* parent)
    : QObject(parent),
      m_busWorker(std::make_unique<WorkerEntryImpl<BusTrackerWorker>>(this)),
      m_routeWorker(std::make_unique<WorkerEntryImpl<BusRouteWorker>>(this))
{
    auto* busWorker = m_busWorker->typedWorker();
    auto* routeWorker = m_routeWorker->typedWorker();

    connect(busWorker, &BusTrackerWorker::busArrivalUpdated, this, &BusInfoService::onBusArrivalUpdated,
            Qt::QueuedConnection);
    connect(busWorker, &BusTrackerWorker::fetchFailed, [](const QString& error) {
        qWarning().noquote() << "Bus fetch failed:" << error;
    });
    connect(routeWorker, &BusRouteWorker::busRouteReady, this, &BusInfoService::onBusRouteReady,
            Qt::QueuedConnection);
    connect(routeWorker, &BusRouteWorker::fetchFailed, [](const QString& error) {
        qWarning().noquote() << "Bus route fetch failed:" << error;
    });
}

BusInfoService::~BusInfoService()
{
    m_busWorker->stop();
    m_routeWorker->stop();

    m_busWorker->thread()->quit();
    m_routeWorker->thread()->quit();
    m_busWorker->thread()->wait();
    m_routeWorker->thread()->wait();
}

void BusInfoService::startThread(WorkerEntry* entry)
{
    if (entry && !entry->thread()->isRunning())
    {
        entry->thread()->start();
    }
}

void BusInfoService::fetchBusRoute(const QString& busNo, const QString& accountKey)
{
    const QString targetBus = busNo.trimmed();
    if (targetBus.isEmpty())
    {
        return;
    }

    if (!accountKey.trimmed().isEmpty())
    {
        m_accountKey = accountKey.trimmed();
    }

    startThread(m_routeWorker.get());
    const QString key = m_accountKey;
    qWarning().noquote() << "Fetching route for bus service:" << targetBus;
    auto* worker = m_routeWorker->typedWorker();
    QMetaObject::invokeMethod(worker, [worker, targetBus, key]() { worker->fetchRouteForBus(targetBus, key); },
                              Qt::QueuedConnection);
}

void BusInfoService::onBusRouteReady(const QString& busNo, const QList<BusRoute>& routes)
{
    m_currentBusNo = busNo;

    for (int i = m_activeRoutes.size() - 1; i >= 0; --i)
    {
        if (m_activeRoutes[i].serviceNo.compare(busNo, Qt::CaseInsensitive) == 0)
        {
            m_activeRoutes.removeAt(i);
        }
    }
    m_activeRoutes.append(routes);
    emit stateChanged();
}

void BusInfoService::trackBusStop(const QString& stopCode, const QString& accountKey)
{
    const QString targetStop = stopCode.trimmed();
    if (targetStop.isEmpty())
    {
        return;
    }

    if (!accountKey.trimmed().isEmpty())
    {
        m_accountKey = accountKey.trimmed();
    }

    startThread(m_busWorker.get());
    startThread(m_routeWorker.get());

    m_activeRoutes.clear();
    emit stateChanged();

    const QString key = m_accountKey;
    qWarning().noquote() << "Tracking bus stop:" << targetStop;
    auto* worker = m_busWorker->typedWorker();
    QMetaObject::invokeMethod(worker, [worker, targetStop, key]() { worker->trackBusStop(targetStop, key, 15000); },
                              Qt::QueuedConnection);
}

void BusInfoService::onBusArrivalUpdated(const BusStopSnapshot& snapshot)
{
    m_currentSnapshot = snapshot;
    emit stateChanged();
    emit busArrivalSnapshotUpdated(snapshot);

    for (const BusService& service : snapshot.services)
    {
        if (!service.serviceNo.isEmpty())
        {
            fetchBusRoute(service.serviceNo, m_accountKey);
        }
    }
}

void BusInfoService::clearBusInfo()
{
    auto* busWorker = m_busWorker->typedWorker();
    auto* routeWorker = m_routeWorker->typedWorker();
    QMetaObject::invokeMethod(busWorker, &BusTrackerWorker::stop, Qt::QueuedConnection);
    QMetaObject::invokeMethod(routeWorker, &BusRouteWorker::stop, Qt::QueuedConnection);

    m_currentBusNo.clear();
    m_activeRoutes.clear();
    m_currentSnapshot = BusStopSnapshot();
    emit stateChanged();
    emit busInfoCleared();
}
