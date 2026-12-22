#ifndef EBLMEASUREMENT_H
#define EBLMEASUREMENT_H

#include "geoTransform.h"

#include <QMatrix4x4>
#include <QPointF>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

inline std::optional<double> eblDistanceMetres(const QMatrix4x4& mapToScreen, const MapProperty& property,
                                               const QPointF& start, const QPointF& end)
{
    // Invert the 2D transform in double precision to retain small nonzero zoom scales.
    const double a = mapToScreen(0, 0), b = mapToScreen(0, 1);
    const double c = mapToScreen(1, 0), d = mapToScreen(1, 1);
    const double determinant = a * d - b * c;
    if (!std::isfinite(determinant) || determinant == 0
        || !std::isfinite(property.mapBuildScale) || property.mapBuildScale <= 0
        || !std::isfinite(property.centerY)
        || !std::isfinite(start.x()) || !std::isfinite(start.y())
        || !std::isfinite(end.x()) || !std::isfinite(end.y()))
        return std::nullopt;

    const auto toMap = [&](const QPointF& point) {
        const double x = point.x() - mapToScreen(0, 3);
        const double y = point.y() - mapToScreen(1, 3);
        return QPointF((d * x - b * y) / determinant, (a * y - c * x) / determinant);
    };
    const QPointF first = toMap(start);
    const QPointF second = toMap(end);
    if (!std::isfinite(first.x()) || !std::isfinite(first.y())
        || !std::isfinite(second.x()) || !std::isfinite(second.y()))
        return std::nullopt;

    constexpr double radians = std::numbers::pi / 180.0;
    constexpr double earthRadiusMetres = 6371008.8;
    const double latitude1 = WGS84WEBMERCATOR_TO_WGS84(property.centerY + first.y() / property.mapBuildScale)
                             * radians;
    const double latitude2 = WGS84WEBMERCATOR_TO_WGS84(property.centerY + second.y() / property.mapBuildScale)
                             * radians;
    const double deltaLongitude = (second.x() - first.x()) / property.mapBuildScale * radians;
    const double sinLatitude = std::sin((latitude2 - latitude1) / 2);
    const double sinLongitude = std::sin(deltaLongitude / 2);
    const double haversine = sinLatitude * sinLatitude
                             + std::cos(latitude1) * std::cos(latitude2) * sinLongitude * sinLongitude;
    if (!std::isfinite(haversine))
        return std::nullopt;
    return 2 * earthRadiusMetres * std::asin(std::sqrt(std::clamp(haversine, 0.0, 1.0)));
}

#endif
