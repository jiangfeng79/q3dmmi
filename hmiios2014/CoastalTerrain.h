#ifndef COASTALTERRAIN_H
#define COASTALTERRAIN_H

#include <QMetaType>
#include <QPainterPath>

#include <atomic>
#include <functional>
#include <map>
#include <memory>

#include "SyntheticTerrain.h"
#include "layerGeometry.h"

struct TerrainContours
{
    std::shared_ptr<const LayerGeometry> coast;
    std::shared_ptr<const LayerGeometry> reclaimed;
    std::shared_ptr<const LayerGeometry> water;
};
Q_DECLARE_METATYPE(TerrainContours)

struct CoastalTerrainMeshes
{
    std::shared_ptr<const TerrainMesh> land;
    std::shared_ptr<const TerrainMesh> sea;
    std::shared_ptr<const TerrainMesh> inlandWater;
    QString error;
    bool cancelled = false;
    std::shared_ptr<const TerrainMesh> landEdges;
};

class CoastalTerrain
{
public:
    static constexpr float BoardHeightMetres = 3.0f;
    struct Lake
    {
        QPainterPath footprint;
        float elevation;
    };

    CoastalTerrain(TerrainParameters parameters, const TerrainContours& contours, bool inlandWaterEnabled = true,
                   bool landBoard = false);
    const TerrainParameters& parameters() const { return m_terrain.parameters(); }
    const QPainterPath& landFootprint() const { return m_land; }
    const QPainterPath& seaFootprint() const { return m_sea; }
    const std::vector<Lake>& lakes() const { return m_lakes; }
    int discardedWaterFragments() const { return m_discardedWaterFragments; }
    float elevationAt(double mapX, double mapY) const;
    float landElevationAt(double mapX, double mapY) const;
    using LandBatchCallback = std::function<void(std::shared_ptr<const TerrainMesh>)>;
    CoastalTerrainMeshes generateMeshes(const std::atomic<bool>* cancelled = nullptr,
                                        const LandBatchCallback& publishLand = {}) const;
    std::shared_ptr<const TerrainMesh> generateSeaWaveMesh(const std::atomic<bool>* cancelled = nullptr) const;

private:
    struct Segment
    {
        QPointF a;
        QPointF b;
        int region;
    };
    void indexBoundary(const QPainterPath& path, int region);
    std::vector<std::pair<int, double>> boundaryDistances(const QPointF& point) const;
    SyntheticTerrain m_terrain;
    bool m_landBoard;
    QPainterPath m_land;
    QPainterPath m_sea;
    std::vector<Lake> m_lakes;
    int m_discardedWaterFragments = 0;
    std::vector<Segment> m_segments;
    std::map<std::pair<int, int>, std::vector<size_t>> m_buckets;
    static constexpr double ShoreWidth = 1000;
};

#endif
