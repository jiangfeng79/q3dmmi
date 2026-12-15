#ifndef BUSINFOSERVICE_H
#define BUSINFOSERVICE_H

#include <QObject>

#include <memory>

#include "WorkerEntry.h"
#include "busRoute.h"
#include "busTracker.h"

class BusInfoService : public QObject
{
    Q_OBJECT

public:
    explicit BusInfoService(QObject* parent = nullptr);
    ~BusInfoService() override;

    const QList<BusRoute>& activeRoutes() const { return m_activeRoutes; }
    const QString& currentBusNo() const { return m_currentBusNo; }
    const BusStopSnapshot& currentSnapshot() const { return m_currentSnapshot; }

public slots:
    void fetchBusRoute(const QString& busNo, const QString& accountKey = QString());
    void trackBusStop(const QString& stopCode, const QString& accountKey = QString());
    void clearBusInfo();

signals:
    void stateChanged();
    void busArrivalSnapshotUpdated(const BusStopSnapshot& snapshot);
    void busInfoCleared();

private slots:
    void onBusRouteReady(const QString& busNo, const QList<BusRoute>& routes);
    void onBusArrivalUpdated(const BusStopSnapshot& snapshot);

private:
    void startThread(WorkerEntry* entry);

    std::unique_ptr<WorkerEntryImpl<BusTrackerWorker>> m_busWorker;
    std::unique_ptr<WorkerEntryImpl<BusRouteWorker>> m_routeWorker;
    QString m_accountKey;
    QList<BusRoute> m_activeRoutes;
    QString m_currentBusNo;
    BusStopSnapshot m_currentSnapshot;
};

#endif  // BUSINFOSERVICE_H
