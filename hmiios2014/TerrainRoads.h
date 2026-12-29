#ifndef TERRAINROADS_H
#define TERRAINROADS_H

#include <QMetaType>

#include <array>
#include <atomic>
#include <memory>
#include <optional>
#include <vector>

#include "CoastalTerrain.h"

class TerrainSurfaceIndex;
class RoadGraph;
struct BusRoute;
std::shared_ptr<const TerrainSurfaceIndex> buildTerrainSurfaceIndex(const CoastalTerrainMeshes& terrain,
                                                                    const std::atomic<bool>* cancelled = nullptr);
std::shared_ptr<const TerrainSurfaceIndex> buildTerrainLandSurfaceIndex(const CoastalTerrainMeshes& terrain,
                                                                        const std::atomic<bool>* cancelled = nullptr);
std::optional<float> terrainSurfaceHeight(const TerrainSurfaceIndex& index, double x, double z);
std::vector<std::array<QVector3D, 3>> clipTriangleToTerrainLand(const TerrainSurfaceIndex& index,
                                                                const std::array<QVector3D, 3>& triangle,
                                                                const std::atomic<bool>* cancelled = nullptr);

struct TerrainRoadSources
{
    std::shared_ptr<const LayerGeometry> mainRoads;
    std::shared_ptr<const LayerGeometry> minorRoads;
    std::shared_ptr<const LayerGeometry> motorWays;
    std::shared_ptr<const LayerGeometry> railways;
    std::shared_ptr<const QList<BusRoute>> busRoutes;
    std::shared_ptr<const RoadGraph> roadGraph;
    std::shared_ptr<const LayerGeometry> airWays;
};
Q_DECLARE_METATYPE(TerrainRoadSources)

struct TerrainRoadMesh
{
    std::shared_ptr<const TerrainMesh> mesh;
    std::size_t skippedSegments = 0;
    bool cancelled = false;
    QString error;
};

TerrainRoadMesh generateTerrainRoads(const LayerGeometry& roads, const CoastalTerrainMeshes& terrain, float width,
                                     const std::atomic<bool>* cancelled = nullptr, float heightOffset = 2.0f);

#endif
