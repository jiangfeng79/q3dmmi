#ifndef TERRAINGEOMETRY_H
#define TERRAINGEOMETRY_H

#include <QFutureWatcher>
#include <QQuick3DGeometry>
#include <QVariant>

#include <memory>
#include <optional>

#include "CoastalTerrain.h"
#include "SyntheticTerrain.h"
#include "TerrainBuildings.h"

class TerrainSurfaceIndex;
struct TerrainGenerationResult
{
    CoastalTerrainMeshes meshes;
    std::shared_ptr<const TerrainSurfaceIndex> surfaceIndex;
    std::shared_ptr<const TerrainMesh> seaRender;
    std::shared_ptr<const TerrainMesh> inlandWaterRender;
    QByteArray seaWireIndices;
    QByteArray inlandWaterWireIndices;
    std::shared_ptr<const TerrainMesh> landBatch;
    QByteArray landBatchVertices;
    QByteArray landBatchIndices;
    QRectF mapBounds;
};

class TerrainGeometry : public QQuick3DGeometry
{
    Q_OBJECT
    Q_PROPERTY(
        float verticalExaggeration READ verticalExaggeration WRITE setVerticalExaggeration NOTIFY parametersChanged)
    Q_PROPERTY(int gridResolution READ gridResolution WRITE setGridResolution NOTIFY parametersChanged)
    Q_PROPERTY(quint32 seed READ seed WRITE setSeed NOTIFY parametersChanged)
    Q_PROPERTY(QVector3D terrainCenter READ terrainCenter NOTIFY boundsChanged)
    Q_PROPERTY(float terrainRadius READ terrainRadius NOTIFY boundsChanged)
    Q_PROPERTY(int generationCount READ generationCount NOTIFY meshChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorChanged)
    Q_PROPERTY(QVariant contours READ contours WRITE setContours NOTIFY contoursChanged)
    Q_PROPERTY(bool inlandWaterEnabled READ inlandWaterEnabled WRITE setInlandWaterEnabled NOTIFY parametersChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QAbstractItemModel* landPatches READ landPatches CONSTANT)
    Q_PROPERTY(int landPatchCount READ landPatchCount NOTIFY landPatchesChanged)
    Q_PROPERTY(QQuick3DGeometry* seaGeometry READ seaGeometry CONSTANT)
    Q_PROPERTY(QQuick3DGeometry* inlandWaterGeometry READ inlandWaterGeometry CONSTANT)
    Q_PROPERTY(QQuick3DGeometry* seaWireGeometry READ seaWireGeometry CONSTANT)
    Q_PROPERTY(QQuick3DGeometry* inlandWaterWireGeometry READ inlandWaterWireGeometry CONSTANT)
    Q_PROPERTY(QQuick3DGeometry* landEdgeGeometry READ landEdgeGeometry CONSTANT)
    Q_PROPERTY(float landBoardHeight READ landBoardHeight CONSTANT)
    Q_PROPERTY(float seaWaveHeightLimit READ seaWaveHeightLimit CONSTANT)
    Q_PROPERTY(bool hasSea READ hasSea NOTIFY meshChanged)
    Q_PROPERTY(bool hasInlandWater READ hasInlandWater NOTIFY meshChanged)
    Q_PROPERTY(QAbstractItemModel* buildingMeshes READ buildingMeshes CONSTANT)
    Q_PROPERTY(bool buildingsLoading READ buildingsLoading NOTIFY buildingsLoadingChanged)

public:
    explicit TerrainGeometry(QQuick3DObject* parent = nullptr);
    float verticalExaggeration() const { return m_parameters.verticalExaggeration; }
    int gridResolution() const { return m_parameters.columns; }
    quint32 seed() const { return m_parameters.seed; }
    QVector3D terrainCenter() const;
    float terrainRadius() const;
    Q_INVOKABLE QVariantMap pickRay(const QVector3D& origin, const QVector3D& direction, double maximumDistance,
                                    bool includeBuildings = true) const;
    Q_INVOKABLE QVariantMap mapCoordinates(double x, double z) const;
    Q_INVOKABLE QVariantMap flightPosition(double latitude, double longitude, double altitudeFeet) const;
    Q_INVOKABLE QVariantMap groundPosition(double latitude, double longitude) const;
    Q_INVOKABLE QRectF buildingLabelBounds(const QVariantList& frustum) const;
    std::optional<QVector3D> flightWorldPosition(double latitude, double longitude, double altitudeFeet) const;
    int generationCount() const { return m_generationCount; }
    QString errorString() const { return m_error; }
    const std::shared_ptr<const TerrainMesh>& mesh() const { return m_mesh; }
    CoastalTerrainMeshes sceneMeshes() const { return m_scene; }
    MapProperty sceneMapProperty() const { return m_sceneMapProperty; }
    void setVerticalExaggeration(float value);
    void setGridResolution(int value);
    void setSeed(quint32 value);
    QVariant contours() const { return m_contours; }
    void setContours(const QVariant& value);
    bool inlandWaterEnabled() const { return m_inlandWaterEnabled; }
    void setInlandWaterEnabled(bool value);
    bool busy() const { return m_busy; }
    QAbstractItemModel* landPatches() { return &m_landPatches; }
    int landPatchCount() const { return m_landPatches.rowCount(); }
    QQuick3DGeometry* seaGeometry() const { return m_seaGeometry; }
    QQuick3DGeometry* inlandWaterGeometry() const { return m_inlandWaterGeometry; }
    QQuick3DGeometry* seaWireGeometry() const { return m_seaWireGeometry; }
    QQuick3DGeometry* inlandWaterWireGeometry() const { return m_inlandWaterWireGeometry; }
    QQuick3DGeometry* landEdgeGeometry() const { return m_landEdgeGeometry; }
    float landBoardHeight() const { return CoastalTerrain::BoardHeightMetres; }
    float seaWaveHeightLimit() const { return 72.0f; }
    bool hasSea() const { return bool(m_scene.sea); }
    bool hasInlandWater() const { return bool(m_scene.inlandWater); }
    QAbstractItemModel* buildingMeshes() { return m_buildings.model(); }
    bool buildingsLoading() const { return m_buildings.isLoading(); }
    ~TerrainGeometry() override;

signals:
    void parametersChanged();
    void meshChanged();
    void boundsChanged();
    void errorChanged();
    void contoursChanged();
    void busyChanged();
    void landPatchesChanged();
    void buildingsLoadingChanged();
    void buildingsError(const QString& message);

protected:
    void componentComplete() override;

private:
    std::optional<QVector3D> surfaceWorldPosition(double latitude, double longitude) const;
    void applyParameters(const TerrainParameters& parameters);
    void reportError(const char* message);
    void rejectInput(const char* message);
    void startGeneration();
    void clearLandPatches();
    void submitSeaMesh(const std::shared_ptr<const TerrainMesh>& mesh, const QByteArray& wireIndices);
    std::pair<QVector3D, QVector3D> sceneBounds() const;
    using PackedMesh = std::pair<QByteArray, QByteArray>;
    static PackedMesh packMesh(const std::shared_ptr<const TerrainMesh>& mesh);
    static QByteArray packWireIndices(const std::shared_ptr<const TerrainMesh>& mesh,
                                      const std::atomic<bool>* cancelled);
    static void submitMesh(QQuick3DGeometry& geometry, const std::shared_ptr<const TerrainMesh>& mesh,
                           const PackedMesh& packed);
    TerrainParameters m_parameters;
    std::shared_ptr<const TerrainMesh> m_mesh;
    int m_generationCount = 0;
    QString m_error;
    QVariant m_contours;
    bool m_inlandWaterEnabled = true;
    bool m_busy = false;
    bool m_inputsValid = true;
    bool m_parametersValid = true;
    int m_revision = 0;
    int m_runningRevision = 0;
    QFutureWatcher<TerrainGenerationResult> m_watcher;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    CoastalTerrainMeshes m_scene;
    std::shared_ptr<const TerrainSurfaceIndex> m_surfaceIndex;
    MapProperty m_sceneMapProperty;
    float m_sceneExaggeration = 1;
    QQuick3DGeometry* m_seaGeometry;
    QQuick3DGeometry* m_inlandWaterGeometry;
    QQuick3DGeometry* m_seaWireGeometry;
    QQuick3DGeometry* m_inlandWaterWireGeometry;
    QQuick3DGeometry* m_landEdgeGeometry;
    TerrainGeometryModel m_landPatches;
    std::optional<std::pair<QVector3D, QVector3D>> m_streamingBounds;
    TerrainBuildings m_buildings;
    std::pair<QVector3D, QVector3D> m_lastSceneBounds;
};

#endif
