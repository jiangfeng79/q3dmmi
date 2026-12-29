#include <QCoreApplication>
#include <QMetaObject>

#include "BusInfoService.h"

static bool deliverRoute(BusInfoService& service, const QString& busNo, const QList<BusRoute>& routes)
{
    return QMetaObject::invokeMethod(&service, "onBusRouteReady", Qt::DirectConnection, Q_ARG(QString, busNo),
                                     Q_ARG(QList<BusRoute>, routes));
}

int main(int argc, char* argv[])
{
    QCoreApplication application(argc, argv);
    BusInfoService service;
    int routeChanges = 0;
    QObject::connect(&service, &BusInfoService::routesChanged, [&] { ++routeChanges; });

    BusRoute firstRoute;
    firstRoute.serviceNo = QStringLiteral("36");
    firstRoute.direction = 1;
    if (!deliverRoute(service, QStringLiteral("36"), {firstRoute}))
    {
        return 1;
    }

    BusRoute otherRoute;
    otherRoute.serviceNo = QStringLiteral("858");
    if (!deliverRoute(service, QStringLiteral("858"), {otherRoute}))
    {
        return 2;
    }

    BusRoute replacementRoute;
    replacementRoute.serviceNo = QStringLiteral("36");
    replacementRoute.direction = 2;
    if (!deliverRoute(service, QStringLiteral("36"), {replacementRoute}))
    {
        return 3;
    }

    if (service.activeRoutes().size() != 2 || service.currentBusNo() != QStringLiteral("36"))
    {
        return 4;
    }
    if (service.activeRouteCount() != 2 || service.qmlRoutes().size() != 2 || routeChanges != 3)
    {
        return 5;
    }
    if (!deliverRoute(service, QStringLiteral("36"), {replacementRoute}) || routeChanges != 3)
    {
        return 11;
    }

    bool replacedRouteFound = false;
    for (const BusRoute& route : service.activeRoutes())
    {
        if (route.serviceNo.compare(QStringLiteral("36"), Qt::CaseInsensitive) == 0 && route.direction == 2)
        {
            replacedRouteFound = true;
        }
    }
    if (!replacedRouteFound)
    {
        return 6;
    }

    BusStopSnapshot snapshot;
    snapshot.busStopCode = QStringLiteral("12345");
    BusService arrival;
    arrival.nextBus.estimatedArrival = QStringLiteral("2026-01-01T00:00:00");
    snapshot.services.append(arrival);
    if (!QMetaObject::invokeMethod(&service, "onBusArrivalUpdated", Qt::DirectConnection,
                                   Q_ARG(BusStopSnapshot, snapshot)))
    {
        return 7;
    }
    const QVariantList arrivals = service.qmlArrivals();
    if (service.currentStopCode() != QStringLiteral("12345") || service.arrivalServiceCount() != 1
        || arrivals.size() != 1
        || arrivals.first()
                   .toMap()
                   .value(QStringLiteral("nextBus"))
                   .toMap()
                   .value(QStringLiteral("estimatedArrival"))
                   .toString()
               != QStringLiteral("2026-01-01T00:00:00")
        || routeChanges != 3)
    {
        return 8;
    }

    service.clearBusInfo();
    if (!service.activeRoutes().isEmpty() || !service.currentBusNo().isEmpty()
        || !service.currentSnapshot().busStopCode.isEmpty())
    {
        return 9;
    }
    if (!service.qmlRoutes().isEmpty() || !service.qmlArrivals().isEmpty() || routeChanges != 4)
    {
        return 10;
    }

    return 0;
}
