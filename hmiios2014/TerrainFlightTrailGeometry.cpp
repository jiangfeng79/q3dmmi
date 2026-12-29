#include "TerrainFlightTrailGeometry.h"

#include <QDebug>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <limits>
#include <new>
#include <optional>

TerrainFlightTrailGeometry::TerrainFlightTrailGeometry(QQuick3DObject* parent) : QQuick3DGeometry(parent)
{
    setStride(7 * sizeof(float));
    setPrimitiveType(PrimitiveType::Triangles);
    addAttribute(Attribute::PositionSemantic, 0, Attribute::F32Type);
    addAttribute(Attribute::ColorSemantic, 3 * sizeof(float), Attribute::F32Type);
}

void TerrainFlightTrailGeometry::componentComplete()
{
    QQuick3DGeometry::componentComplete();
    invalidate();
}

void TerrainFlightTrailGeometry::setTerrain(TerrainGeometry* terrain)
{
    if (m_terrain == terrain)
        return;
    if (m_terrain)
        disconnect(m_terrain, nullptr, this, nullptr);
    m_terrain = terrain;
    if (m_terrain)
        connect(m_terrain, &TerrainGeometry::meshChanged, this, &TerrainFlightTrailGeometry::invalidate);
    emit inputsChanged();
    invalidate();
}

void TerrainFlightTrailGeometry::setAircraft(const QVariantList& aircraft)
{
    if (m_aircraft == aircraft)
        return;
    m_aircraft = aircraft;
    emit inputsChanged();
    invalidate();
}

void TerrainFlightTrailGeometry::setWidth(float width)
{
    if (!std::isfinite(width) || width <= 0)
    {
        reportError(QStringLiteral("Flight trail width must be finite and positive"));
        return;
    }
    if (m_width == width)
        return;
    m_width = width;
    emit inputsChanged();
    invalidate();
}

void TerrainFlightTrailGeometry::setEnabled(bool enabled)
{
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    emit inputsChanged();
    if (enabled && m_dirty)
        invalidate();
}

void TerrainFlightTrailGeometry::invalidate()
{
    m_dirty = true;
    if (!isComponentComplete() || !m_enabled || m_scheduled)
        return;
    m_scheduled = true;
    QTimer::singleShot(0, this, [this] {
        m_scheduled = false;
        if (m_enabled && m_dirty)
            rebuild();
    });
}

void TerrainFlightTrailGeometry::rebuild()
{
    if (!m_terrain || !m_terrain->mesh())
        return;
    try
    {
        QByteArray data;
        QVector3D minimum(std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                          std::numeric_limits<float>::max());
        QVector3D maximum(std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(),
                          std::numeric_limits<float>::lowest());
        const auto append = [&](const QVector3D& point, float alpha) {
            const float vertex[]{point.x(), point.y(), point.z(), 1, 1, 1, alpha};
            data.append(reinterpret_cast<const char*>(vertex), sizeof(vertex));
            for (int axis = 0; axis < 3; ++axis)
            {
                minimum[axis] = std::min(minimum[axis], point[axis]);
                maximum[axis] = std::max(maximum[axis], point[axis]);
            }
        };
        for (const QVariant& value : m_aircraft)
        {
            const QVariantList history = value.toMap().value(QStringLiteral("history")).toList();
            const qsizetype start = std::max(qsizetype(0), history.size() - 90);
            std::optional<QVector3D> previous;
            for (qsizetype i = start; i < history.size(); ++i)
            {
                const QVariantMap sample = history[i].toMap();
                if (!sample.contains(QStringLiteral("latitude")) || !sample.contains(QStringLiteral("longitude"))
                    || !sample.contains(QStringLiteral("altitude")))
                {
                    reportError(QStringLiteral("Flight trail sample is missing coordinates or altitude"));
                    return;
                }
                const auto point = m_terrain->flightWorldPosition(sample.value(QStringLiteral("latitude")).toDouble(),
                                                                  sample.value(QStringLiteral("longitude")).toDouble(),
                                                                  sample.value(QStringLiteral("altitude")).toDouble());
                if (previous && point)
                {
                    const QVector3D delta = *point - *previous;
                    const double length = std::hypot(double(delta.x()), double(delta.z()));
                    if (length > 1e-6)
                    {
                        const QVector3D side(-delta.z() / length * m_width / 2, 0, delta.x() / length * m_width / 2);
                        const float alpha0 = 0.1f + 0.9f * float(i - start - 1) / float(history.size() - start - 1);
                        const float alpha1 = 0.1f + 0.9f * float(i - start) / float(history.size() - start - 1);
                        append(*previous + side, alpha0);
                        append(*previous - side, alpha0);
                        append(*point + side, alpha1);
                        append(*point + side, alpha1);
                        append(*previous - side, alpha0);
                        append(*point - side, alpha1);
                    }
                }
                previous = point;
            }
        }
        setVertexData(data);
        setBounds(data.isEmpty() ? QVector3D() : minimum, data.isEmpty() ? QVector3D() : maximum);
        update();
        m_dirty = false;
        if (!m_error.isEmpty())
        {
            m_error.clear();
            emit errorChanged();
        }
    }
    catch (const std::bad_alloc& error)
    {
        reportError(QString::fromUtf8(error.what()));
    }
}

void TerrainFlightTrailGeometry::reportError(const QString& error)
{
    m_error = error;
    qWarning().noquote() << "Unable to generate 3D flight trails:" << error;
    emit errorChanged();
}
