#ifndef TERRAINLANDUSEGEOMETRY_H
#define TERRAINLANDUSEGEOMETRY_H

#include <QFutureWatcher>
#include <QMap>
#include <QPointer>
#include <QQuick3DGeometry>
#include <QSet>
#include <QStringList>
#include <QVariantList>
#include <QVector3D>

#include <atomic>
#include <memory>

#include "TerrainGeometry.h"

struct TerrainLandUseResult
{
    QByteArray vertices;
    QMap<QString, QByteArray> typeIndices;
    QVector3D boundsMinimum;
    QVector3D boundsMaximum;
    QVariantList typeLegend;
    int featureCount = 0;
    bool cancelled = false;
    QString error;
};

class TerrainLandUseGeometry : public QQuick3DGeometry
{
    Q_OBJECT
    Q_PROPERTY(TerrainGeometry* terrain READ terrain WRITE setTerrain NOTIFY inputsChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY inputsChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(int featureCount READ featureCount NOTIFY meshChanged)
    Q_PROPERTY(int generationCount READ generationCount NOTIFY meshChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorChanged)
    Q_PROPERTY(QVariantList typeLegend READ typeLegend NOTIFY meshChanged)
    Q_PROPERTY(QStringList hiddenTypes READ hiddenTypes WRITE setHiddenTypes NOTIFY typeVisibilityChanged)
    Q_PROPERTY(qsizetype visibleVertexCount READ visibleVertexCount NOTIFY typeVisibilityChanged)

public:
    explicit TerrainLandUseGeometry(QQuick3DObject* parent = nullptr);
    ~TerrainLandUseGeometry() override;

    TerrainGeometry* terrain() const { return m_terrain.data(); }
    bool enabled() const { return m_enabled; }
    bool busy() const { return m_busy; }
    int featureCount() const { return m_featureCount; }
    int generationCount() const { return m_generationCount; }
    QString errorString() const { return m_error; }
    QVariantList typeLegend() const { return m_typeLegend; }
    QStringList hiddenTypes() const { return m_hiddenTypes.values(); }
    qsizetype visibleVertexCount() const { return m_visibleVertexCount; }
    void setTerrain(TerrainGeometry* terrain);
    void setEnabled(bool enabled);
    void setHiddenTypes(const QStringList& types);
    Q_INVOKABLE void setTypeVisible(const QString& type, bool visible);

signals:
    void inputsChanged();
    void busyChanged();
    void meshChanged();
    void errorChanged();
    void typeVisibilityChanged();

protected:
    void componentComplete() override;

private:
    void invalidate();
    void startGeneration();
    void reportError(const QString& message);
    void updateVisibleTypes();

    QPointer<TerrainGeometry> m_terrain;
    bool m_enabled = false;
    bool m_busy = false;
    bool m_dirty = true;
    int m_revision = 0;
    int m_runningRevision = 0;
    int m_featureCount = 0;
    int m_generationCount = 0;
    QString m_error;
    QVariantList m_typeLegend;
    QByteArray m_allVertices;
    QMap<QString, QByteArray> m_typeIndices;
    QSet<QString> m_hiddenTypes;
    qsizetype m_visibleVertexCount = 0;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    QFutureWatcher<TerrainLandUseResult> m_watcher;
};

#endif
