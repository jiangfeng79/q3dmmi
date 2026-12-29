#ifndef TERRAINBUILDINGS_H
#define TERRAINBUILDINGS_H

#include <QAbstractListModel>
#include <QFutureWatcher>
#include <QQuick3DGeometry>

#include <atomic>
#include <memory>
#include <vector>

#include "SyntheticTerrain.h"
#include "layerGeometry.h"

class TerrainGeometry;

struct BuildingBatch
{
    std::shared_ptr<const TerrainMesh> mesh;
    QByteArray vertices;
    QByteArray indices;
    QString error;
};

class TerrainGeometryModel : public QAbstractListModel
{
    Q_OBJECT
public:
    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void append(QQuick3DGeometry* geometry);
    void clear();

private:
    QList<QQuick3DGeometry*> m_geometries;
};

// Extrudes the footprints of ./buildings3d/buildings.geojson in the background.
class TerrainBuildings : public QObject
{
    Q_OBJECT
public:
    explicit TerrainBuildings(TerrainGeometry* owner);
    ~TerrainBuildings() override;

    QAbstractItemModel* model() { return &m_model; }
    bool isLoading() const { return m_loading; }
    const std::vector<std::shared_ptr<const TerrainMesh>>& meshes() const { return m_meshes; }
    void load(MapProperty property);

signals:
    void loadingChanged();
    void error(const QString& message);
    void meshesCleared();
    void meshAdded();

private:
    TerrainGeometry* m_owner;
    TerrainGeometryModel m_model;
    std::vector<std::shared_ptr<const TerrainMesh>> m_meshes;
    QFutureWatcher<BuildingBatch> m_watcher;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    MapProperty m_mapProperty;
    MapProperty m_requestedProperty;
    bool m_loading = false;
    bool m_started = false;
    bool m_restartPending = false;
};

#endif
