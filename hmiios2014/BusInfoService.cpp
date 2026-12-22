#include "BusInfoService.h"

#include <QDebug>
#include <QMetaObject>
#include <QVariantMap>

namespace
{
QVariantMap arrivalBusToVariantMap(const ArrivalBus& bus)
{
    return {
        {QStringLiteral("originCode"), bus.originCode},
        {QStringLiteral("destinationCode"), bus.destinationCode},
        {QStringLiteral("estimatedArrival"), bus.estimatedArrival},
        {QStringLiteral("latitude"), bus.latitude},
        {QStringLiteral("longitude"), bus.longitude},
        {QStringLiteral("visitNumber"), bus.visitNumber},
        {QStringLiteral("load"), bus.load},
        {QStringLiteral("feature"), bus.feature},
        {QStringLiteral("type"), bus.type},
        {QStringLiteral("heading"), bus.heading},
    };
}
}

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

QVariantList BusInfoService::qmlRoutes() const
{
    QVariantList routes;
    routes.reserve(m_activeRoutes.size());
    for (const BusRoute& route : m_activeRoutes)
    {
        QVariantList stops;
        stops.reserve(route.stops.size());
        for (const RouteStop& stop : route.stops)
        {
            stops.append(QVariantMap{
                {QStringLiteral("sequence"), stop.sequence},
                {QStringLiteral("distance"), stop.distance},
                {QStringLiteral("busStopCode"), stop.stop.busStopCode},
                {QStringLiteral("roadName"), stop.stop.roadName},
                {QStringLiteral("description"), stop.stop.description},
                {QStringLiteral("latitude"), stop.stop.latitude},
                {QStringLiteral("longitude"), stop.stop.longitude},
            });
        }
        routes.append(QVariantMap{
            {QStringLiteral("serviceNo"), route.serviceNo},
            {QStringLiteral("direction"), route.direction},
            {QStringLiteral("stops"), stops},
        });
    }
    return routes;
}

QVariantList BusInfoService::qmlArrivals() const
{
    QVariantList arrivals;
    arrivals.reserve(m_currentSnapshot.services.size());
    for (const BusService& service : m_currentSnapshot.services)
    {
        arrivals.append(QVariantMap{
            {QStringLiteral("serviceNo"), service.serviceNo},
            {QStringLiteral("nextBus"), arrivalBusToVariantMap(service.nextBus)},
            {QStringLiteral("nextBus2"), arrivalBusToVariantMap(service.nextBus2)},
            {QStringLiteral("nextBus3"), arrivalBusToVariantMap(service.nextBus3)},
        });
    }
    return arrivals;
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
    QList<BusRoute> previousRoutes;
    for (const BusRoute& route : m_activeRoutes)
    {
        if (route.serviceNo.compare(busNo, Qt::CaseInsensitive) == 0)
            previousRoutes.append(route);
    }
    if (previousRoutes == routes)
    {
        emit stateChanged();
        return;
    }

    for (int i = m_activeRoutes.size() - 1; i >= 0; --i)
    {
        if (m_activeRoutes[i].serviceNo.compare(busNo, Qt::CaseInsensitive) == 0)
        {
            m_activeRoutes.removeAt(i);
        }
    }
    m_activeRoutes.append(routes);
    emit routesChanged();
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

    const bool hadRoutes = !m_activeRoutes.isEmpty();
    m_activeRoutes.clear();
    if (hadRoutes)
        emit routesChanged();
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
    const bool hadRoutes = !m_activeRoutes.isEmpty();
    m_activeRoutes.clear();
    m_currentSnapshot = BusStopSnapshot();
    if (hadRoutes)
        emit routesChanged();
    emit stateChanged();
    emit busInfoCleared();
}
