#include "BusInfoService.h"

#include <QCoreApplication>
#include <QMetaObject>

static bool deliverRoute(BusInfoService& service, const QString& busNo, const QList<BusRoute>& routes)
{
    return QMetaObject::invokeMethod(&service, "onBusRouteReady", Qt::DirectConnection, Q_ARG(QString, busNo),
                                     Q_ARG(QList<BusRoute>, routes));
}

int main(int argc, char* argv[])
{
    QCoreApplication application(argc, argv);
    BusInfoService service;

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
        return 5;
    }

    service.clearBusInfo();
    if (!service.activeRoutes().isEmpty() || !service.currentBusNo().isEmpty() ||
        !service.currentSnapshot().busStopCode.isEmpty())
    {
        return 6;
    }

    return 0;
}
