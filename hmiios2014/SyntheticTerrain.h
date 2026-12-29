#ifndef SYNTHETICTERRAIN_H
#define SYNTHETICTERRAIN_H

#include <QPointF>
#include <QRectF>
#include <QVector2D>
#include <QVector3D>

#include <cstdint>
#include <optional>
#include <vector>

struct TerrainParameters
{
    QRectF mapBounds{-25000.0, -25000.0, 50000.0, 50000.0};
    int columns = 129;
    int rows = 129;
    std::uint32_t seed = 1;
    float maximumElevationMetres = 150.0f;
    float verticalExaggeration = 1.0f;
};

struct TerrainVertex
{
    QVector3D position;
    QVector3D normal;
};

struct TerrainRayHit
{
    QVector3D position;
    double distance;
    std::uint32_t triangle;
};

class TerrainMesh
{
public:
    TerrainMesh(std::vector<TerrainVertex> vertices, std::vector<std::uint32_t> indices,
                std::vector<QVector2D> textureCoordinates = {});

    const std::vector<TerrainVertex>& vertices() const { return m_vertices; }
    const std::vector<std::uint32_t>& indices() const { return m_indices; }
    const std::vector<QVector2D>& textureCoordinates() const { return m_textureCoordinates; }
    const QVector3D& boundsMinimum() const { return m_boundsMinimum; }
    const QVector3D& boundsMaximum() const { return m_boundsMaximum; }
    std::optional<TerrainRayHit> intersectRay(const QVector3D& origin, const QVector3D& direction,
                                              double maximumDistance, bool doubleSided = false) const;

private:
    std::vector<TerrainVertex> m_vertices;
    std::vector<std::uint32_t> m_indices;
    std::vector<QVector2D> m_textureCoordinates;
    QVector3D m_boundsMinimum;
    QVector3D m_boundsMaximum;
};

class SyntheticTerrain
{
public:
    explicit SyntheticTerrain(TerrainParameters parameters = {});

    const TerrainParameters& parameters() const { return m_parameters; }
    // Nominal metres; world and grid positions apply vertical exaggeration.
    float elevationAt(double mapX, double mapY) const;
    QVector3D worldPositionAt(double mapX, double mapY) const;
    QVector3D gridWorldPosition(int column, int row) const;
    TerrainMesh generateMesh() const;
    static QPointF mapPosition(const QVector3D& worldPosition);

private:
    TerrainParameters m_parameters;
};

#endif
