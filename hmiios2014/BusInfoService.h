#ifndef BUSINFOSERVICE_H
#define BUSINFOSERVICE_H

#include <QObject>
#include <QVariantList>

#include <memory>

#include "WorkerEntry.h"
#include "busRoute.h"
#include "busTracker.h"

class BusInfoService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString currentBusNo READ qmlCurrentBusNo NOTIFY stateChanged)
    Q_PROPERTY(QString currentStopCode READ currentStopCode NOTIFY stateChanged)
    Q_PROPERTY(int activeRouteCount READ activeRouteCount NOTIFY stateChanged)
    Q_PROPERTY(int arrivalServiceCount READ arrivalServiceCount NOTIFY stateChanged)
    Q_PROPERTY(QVariantList routes READ qmlRoutes NOTIFY routesChanged)
    Q_PROPERTY(QVariantList arrivals READ qmlArrivals NOTIFY stateChanged)

public:
    explicit BusInfoService(QObject* parent = nullptr);
    ~BusInfoService() override;

    const QList<BusRoute>& activeRoutes() const { return m_activeRoutes; }
    const QString& currentBusNo() const { return m_currentBusNo; }
    QString qmlCurrentBusNo() const { return m_currentBusNo; }
    QString currentStopCode() const { return m_currentSnapshot.busStopCode; }
    int activeRouteCount() const { return m_activeRoutes.size(); }
    int arrivalServiceCount() const { return m_currentSnapshot.services.size(); }
    QVariantList qmlRoutes() const;
    QVariantList qmlArrivals() const;
    const BusStopSnapshot& currentSnapshot() const { return m_currentSnapshot; }

public slots:
    void fetchBusRoute(const QString& busNo, const QString& accountKey = QString());
    void trackBusStop(const QString& stopCode, const QString& accountKey = QString());
    void clearBusInfo();

signals:
    void stateChanged();
    void routesChanged();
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
