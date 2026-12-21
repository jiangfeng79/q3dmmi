#include "FlightTrackingService.h"

#include <QCoreApplication>

#include <cmath>

int main(int argc, char* argv[])
{
    QCoreApplication application(argc, argv);
    FlightTrackingService service;

    TrackedAircraft aircraft;
    aircraft.latest.hex = QStringLiteral("abc123");
    for (int i = 0; i < 95; ++i)
        aircraft.history.append({1.0, 100.0 + i * 0.001, {}, 1000 + i});
    TrackingTable firstTable;
    firstTable.insert(aircraft.latest.hex, aircraft);
    service.onTrackingTableUpdated(firstTable);

    if (service.trackingTable().size() != 1 || !service.trackingTable().contains(QStringLiteral("abc123")))
    {
        return 1;
    }
    if (service.aircraftCount() != 1 || service.aircraft().size() != 1 ||
        service.aircraft().first().toMap().value(QStringLiteral("hex")).toString() != QStringLiteral("abc123"))
    {
        return 2;
    }
    const auto item = service.aircraft().first().toMap();
    const auto history = item.value(QStringLiteral("history")).toList();
    if (std::abs(item.value(QStringLiteral("heading")).toDouble() - 90) > 0.01
        || history.size() != 90 || history.first().toMap().value(QStringLiteral("altitude")).toInt() != 1005
        || history.last().toMap().value(QStringLiteral("altitude")).toInt() != 1094)
        return 4;
    aircraft.latest.track = 370;
    firstTable[aircraft.latest.hex] = aircraft;
    service.onTrackingTableUpdated(firstTable);
    if (std::abs(service.aircraft().first().toMap().value(QStringLiteral("heading")).toDouble() - 10) > 0.01)
        return 5;

    TrackingTable replacementTable;
    service.onTrackingTableUpdated(replacementTable);
    if (!service.trackingTable().isEmpty() || service.aircraftCount() != 0 || !service.aircraft().isEmpty())
    {
        return 3;
    }

    return 0;
}
