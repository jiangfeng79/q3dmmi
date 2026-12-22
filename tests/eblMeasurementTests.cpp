#include "EblMeasurement.h"

#include <QDebug>
#include <QVector3D>

#include <cmath>
#include <limits>

int main()
{
    MapProperty property;
    property.centerX = 103.8f;
    const auto measure = [&](const QMatrix4x4& matrix, const QVector3D& first, const QVector3D& second) {
        return eblDistanceMetres(matrix, property, matrix.map(first).toPointF(), matrix.map(second).toPointF());
    };
    const QVector3D origin(0, 0, 0);
    const QVector3D east(10000, 0, 0);
    for (double scale : {1.0, 0.1, 0.00001})
    {
        QMatrix4x4 matrix;
        matrix.translate(500, 300);
        matrix.scale(scale, -scale);
        matrix.rotate(37, 0, 0, 1);
        const auto distance = measure(matrix, origin, east);
        if (!distance || std::abs(*distance - 9988.82) > 0.1)
        {
            qCritical() << "EBL must measure metres independently of zoom, rotation and pan" << scale
                        << (distance ? *distance : -1);
            return 1;
        }
        const auto zero = measure(matrix, origin, origin);
        if (!zero || *zero != 0)
            return 2;
        const auto north = measure(matrix, origin, QVector3D(0, 10000, 0));
        if (!north || std::abs(*north - 9988.82) > 0.1)
        {
            qCritical() << "EBL must measure north-south distances" << scale << (north ? *north : -1);
            return 2;
        }
    }
    property.centerY = static_cast<float>(WGS84_TO_WGS84WEBMERCATOR(60));
    const auto highLatitude = measure(QMatrix4x4(), origin, east);
    if (!highLatitude || std::abs(*highLatitude - 4994.41) > 0.1)
    {
        qCritical() << "EBL must account for Mercator scale distortion" << (highLatitude ? *highLatitude : -1);
        return 3;
    }
    QMatrix4x4 singular;
    singular.scale(0);
    if (eblDistanceMetres(singular, property, {}, {1, 1})
        || eblDistanceMetres(QMatrix4x4(), property, {}, {std::numeric_limits<double>::infinity(), 0}))
    {
        qCritical() << "Invalid measurement transforms must not produce a distance";
        return 4;
    }
    property.mapBuildScale = 0;
    if (eblDistanceMetres(QMatrix4x4(), property, {}, {1, 1}))
    {
        qCritical() << "Invalid map scales must not produce a distance";
        return 4;
    }
    return 0;
}
