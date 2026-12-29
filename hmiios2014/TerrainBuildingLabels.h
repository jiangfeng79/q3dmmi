#ifndef TERRAINBUILDINGLABELS_H
#define TERRAINBUILDINGLABELS_H

#include <QDebug>
#include <QRectF>
#include <QVariantList>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

#include "layerGeometry.h"

class TerrainBuildingLabels
{
public:
    void reset(std::shared_ptr<const LayerGeometry> geometry)
    {
        m_geometry = std::move(geometry);
        m_indices.clear();
        if (!m_geometry)
            return;
        int invalid = 0;
        for (size_t i = 0; i < m_geometry->labels.size(); ++i)
        {
            const auto& label = m_geometry->labels[i];
            if (label.text.empty())
                continue;
            if (!std::isfinite(label.longitude) || !std::isfinite(label.latitude) || std::abs(label.longitude) > 180
                || std::abs(label.latitude) >= 85)
            {
                ++invalid;
                continue;
            }
            m_indices.push_back(i);
        }
        if (invalid)
            qWarning() << "Ignoring building labels with invalid coordinates:" << invalid;
        std::sort(m_indices.begin(), m_indices.end(), [this](size_t a, size_t b) {
            return m_geometry->labels[a].longitude < m_geometry->labels[b].longitude;
        });
    }

    QVariantList inBounds(const QRectF& bounds) const
    {
        QVariantList result;
        if (!m_geometry || bounds.isEmpty())
            return result;
        const auto first = std::lower_bound(
            m_indices.begin(), m_indices.end(), bounds.left(),
            [this](size_t index, double longitude) { return m_geometry->labels[index].longitude < longitude; });
        for (auto it = first; it != m_indices.end(); ++it)
        {
            const auto& label = m_geometry->labels[*it];
            if (label.longitude > bounds.right())
                break;
            if (label.latitude >= bounds.top() && label.latitude <= bounds.bottom())
                result.append(QVariantMap{{QStringLiteral("latitude"), label.latitude},
                                          {QStringLiteral("longitude"), label.longitude},
                                          {QStringLiteral("text"), QString::fromStdString(label.text)},
                                          {QStringLiteral("id"), static_cast<qulonglong>(*it)}});
        }
        return result;
    }

private:
    std::shared_ptr<const LayerGeometry> m_geometry;
    std::vector<size_t> m_indices;
};

#endif
