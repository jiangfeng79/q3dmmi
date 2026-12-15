#include "FlightTrackingService.h"

#include <QCoreApplication>

int main(int argc, char* argv[])
{
    QCoreApplication application(argc, argv);
    FlightTrackingService service;

    TrackedAircraft aircraft;
    aircraft.latest.hex = QStringLiteral("abc123");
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

    TrackingTable replacementTable;
    service.onTrackingTableUpdated(replacementTable);
    if (!service.trackingTable().isEmpty() || service.aircraftCount() != 0 || !service.aircraft().isEmpty())
    {
        return 3;
    }

    return 0;
}
