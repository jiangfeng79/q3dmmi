#ifndef AIRCRAFTGEOMETRY_H
#define AIRCRAFTGEOMETRY_H

#include <QQuick3DGeometry>

class AircraftGeometry : public QQuick3DGeometry
{
    Q_OBJECT

public:
    explicit AircraftGeometry(QQuick3DObject* parent = nullptr);
};

#endif
