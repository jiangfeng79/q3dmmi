#ifndef FLIGHTTRACKINGSERVICE_H
#define FLIGHTTRACKINGSERVICE_H

#include <QObject>
#include <QVariantList>

#include <memory>

#include "WorkerEntry.h"
#include "flightTracker.h"

using TrackingTable = QHash<QString, TrackedAircraft>;

class FlightTrackingService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int aircraftCount READ aircraftCount NOTIFY trackingTableChanged)
    Q_PROPERTY(QVariantList aircraft READ aircraft NOTIFY trackingTableChanged)

public:
    explicit FlightTrackingService(QObject* parent = nullptr);
    ~FlightTrackingService() override;

    const TrackingTable& trackingTable() const { return m_trackingTable; }
    int aircraftCount() const { return m_trackingTable.size(); }
    QVariantList aircraft() const;
    void start();

signals:
    void trackingTableChanged();

public slots:
    void onTrackingTableUpdated(const TrackingTable& table);

private:
    std::unique_ptr<WorkerEntryImpl<TrackerWorker>> m_worker;
    TrackingTable m_trackingTable;
};

#endif  // FLIGHTTRACKINGSERVICE_H
