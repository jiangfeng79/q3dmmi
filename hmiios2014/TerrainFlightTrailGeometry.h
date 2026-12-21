#ifndef TERRAINFLIGHTTRAILGEOMETRY_H
#define TERRAINFLIGHTTRAILGEOMETRY_H

#include "TerrainGeometry.h"

#include <QPointer>
#include <QQuick3DGeometry>
#include <QVariantList>

class TerrainFlightTrailGeometry : public QQuick3DGeometry
{
    Q_OBJECT
    Q_PROPERTY(TerrainGeometry* terrain READ terrain WRITE setTerrain NOTIFY inputsChanged)
    Q_PROPERTY(QVariantList aircraft READ aircraft WRITE setAircraft NOTIFY inputsChanged)
    Q_PROPERTY(float width READ width WRITE setWidth NOTIFY inputsChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY inputsChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorChanged)

public:
    explicit TerrainFlightTrailGeometry(QQuick3DObject* parent = nullptr);
    TerrainGeometry* terrain() const { return m_terrain.data(); }
    QVariantList aircraft() const { return m_aircraft; }
    float width() const { return m_width; }
    bool enabled() const { return m_enabled; }
    QString errorString() const { return m_error; }
    void setTerrain(TerrainGeometry* terrain);
    void setAircraft(const QVariantList& aircraft);
    void setWidth(float width);
    void setEnabled(bool enabled);

signals:
    void inputsChanged();
    void errorChanged();

protected:
    void componentComplete() override;

private:
    void invalidate();
    void rebuild();
    void reportError(const QString& error);
    QPointer<TerrainGeometry> m_terrain;
    QVariantList m_aircraft;
    float m_width = 100;
    bool m_enabled = false;
    bool m_dirty = true;
    bool m_scheduled = false;
    QString m_error;
};

#endif
