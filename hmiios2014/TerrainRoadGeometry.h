#ifndef TERRAINROADGEOMETRY_H
#define TERRAINROADGEOMETRY_H

#include "TerrainGeometry.h"
#include "TerrainRoads.h"

#include <QFutureWatcher>
#include <QPointer>
#include <QQuick3DGeometry>

class TerrainRoadGeometry : public QQuick3DGeometry
{
    Q_OBJECT
    Q_PROPERTY(TerrainGeometry* terrain READ terrain WRITE setTerrain NOTIFY inputsChanged)
    Q_PROPERTY(QVariant sources READ sources WRITE setSources NOTIFY inputsChanged)
    Q_PROPERTY(int roadType READ roadType WRITE setRoadType NOTIFY inputsChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY inputsChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(int generationCount READ generationCount NOTIFY meshChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorChanged)

public:
    explicit TerrainRoadGeometry(QQuick3DObject* parent = nullptr);
    ~TerrainRoadGeometry() override;
    TerrainGeometry* terrain() const { return m_terrain.data(); }
    QVariant sources() const { return m_sources; }
    int roadType() const { return m_roadType; }
    bool enabled() const { return m_enabled; }
    bool busy() const { return m_busy; }
    int generationCount() const { return m_generationCount; }
    QString errorString() const { return m_error; }
    void setTerrain(TerrainGeometry* terrain);
    void setSources(const QVariant& sources);
    void setRoadType(int type);
    void setEnabled(bool enabled);

signals:
    void inputsChanged();
    void busyChanged();
    void meshChanged();
    void errorChanged();

protected:
    void componentComplete() override;

private:
    void invalidate();
    void startGeneration();
    void reportError(const QString& message);
    QPointer<TerrainGeometry> m_terrain;
    QVariant m_sources;
    int m_roadType = 0;
    bool m_enabled = false;
    bool m_busy = false;
    bool m_dirty = true;
    int m_revision = 0;
    int m_runningRevision = 0;
    int m_generationCount = 0;
    QString m_error;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    QFutureWatcher<TerrainRoadMesh> m_watcher;
};

#endif
