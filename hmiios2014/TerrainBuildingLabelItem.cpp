#include "TerrainBuildingLabelItem.h"

#include <QDebug>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QSGTextNode>
#include <QSet>
#include <QTextLayout>
#include <QVector4D>

#include <cmath>
#include <map>

namespace
{
class BuildingLabelNode : public QSGNode
{
public:
    struct Entry
    {
        QSGTextNode* node;
        QString text;
        qreal height;
    };
    ~BuildingLabelNode() override
    {
        for (auto& [id, entry] : entries)
        {
            Q_UNUSED(id);
            if (entry.node->parent())
                entry.node->parent()->removeChildNode(entry.node);
            delete entry.node;
        }
    }
    std::map<qulonglong, Entry> entries;
    quint64 revision = 0;
};
}  // namespace

TerrainBuildingLabelItem::TerrainBuildingLabelItem(QQuickItem* parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
}

void TerrainBuildingLabelItem::setLabels(const QVariantList& labels)
{
    if (m_labels == labels)
        return;
    std::vector<Label> entries;
    entries.reserve(labels.size());
    QSet<qulonglong> ids;
    for (const auto& value : labels)
    {
        const auto label = value.toMap();
        bool validId = false;
        const auto id = label.value(QStringLiteral("labelId")).toULongLong(&validId);
        const auto position = label.value(QStringLiteral("labelPosition"));
        const auto text = label.value(QStringLiteral("labelText")).toString();
        if (!validId || !position.canConvert<QVector3D>() || text.isEmpty() || ids.contains(id))
        {
            qWarning() << "Invalid or duplicate terrain building label";
            continue;
        }
        const auto point = position.value<QVector3D>();
        if (!std::isfinite(point.x()) || !std::isfinite(point.y()) || !std::isfinite(point.z()))
        {
            qWarning() << "Invalid terrain building label position";
            continue;
        }
        ids.insert(id);
        entries.push_back({id, text, point});
    }
    m_labels = labels;
    m_entries = std::move(entries);
    ++m_labelsRevision;
    emit labelsChanged();
    update();
}

void TerrainBuildingLabelItem::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        update();
}

QSGNode* TerrainBuildingLabelItem::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*)
{
    auto* root = static_cast<BuildingLabelNode*>(oldNode);
    if (!root)
        root = new BuildingLabelNode;

    if (root->revision != m_labelsRevision)
    {
        QSet<qulonglong> active;
        for (const auto& label : m_entries)
            active.insert(label.id);
        for (auto it = root->entries.begin(); it != root->entries.end();)
        {
            if (!active.contains(it->first))
            {
                if (it->second.node->parent())
                    it->second.node->parent()->removeChildNode(it->second.node);
                delete it->second.node;
                it = root->entries.erase(it);
            }
            else
                ++it;
        }
        root->revision = m_labelsRevision;
    }

    bool invertible = false;
    const auto view = m_cameraTransform.inverted(&invertible);
    if (!invertible || width() <= 0 || height() <= 0 || m_clipNear <= 0 || m_clipFar <= m_clipNear
        || (!m_perspective && m_magnification <= 0))
    {
        for (auto& [id, entry] : root->entries)
        {
            Q_UNUSED(id);
            if (entry.node->parent())
                root->removeChildNode(entry.node);
        }
        return root;
    }
    QMatrix4x4 projection;
    if (m_perspective)
        projection.perspective(m_fieldOfView, width() / height(), m_clipNear, m_clipFar);
    else
    {
        const float halfWidth = width() / (2 * m_magnification);
        const float halfHeight = height() / (2 * m_magnification);
        projection.ortho(-halfWidth, halfWidth, -halfHeight, halfHeight, m_clipNear, m_clipFar);
    }
    const auto transform = projection * view;
    QFont font = QGuiApplication::font();
    font.setPixelSize(12);
    for (const auto& label : m_entries)
    {
        const QVector4D clip = transform * QVector4D(label.position, 1);
        const bool inDepth = clip.w() > 0 && clip.z() >= -clip.w() && clip.z() <= clip.w();
        const float x = inDepth ? (clip.x() / clip.w() + 1) * width() / 2 : -1;
        const float y = inDepth ? (1 - clip.y() / clip.w()) * height() / 2 : -1;
        const bool visible = std::isfinite(x) && std::isfinite(y) && x >= 0 && x < width() && y >= 0 && y < height();
        auto it = root->entries.find(label.id);
        if (!visible)
        {
            if (it != root->entries.end() && it->second.node->parent())
                root->removeChildNode(it->second.node);
            continue;
        }
        if (it != root->entries.end() && it->second.text != label.text)
        {
            if (it->second.node->parent())
                root->removeChildNode(it->second.node);
            delete it->second.node;
            root->entries.erase(it);
            it = root->entries.end();
        }
        if (it == root->entries.end())
        {
            auto* node = window()->createTextNode();
            if (!node)
            {
                qWarning() << "Unable to create a terrain building label node";
                continue;
            }
            node->setColor(Qt::white);
            node->setTextStyle(QSGTextNode::Outline);
            node->setStyleColor(QColor(QStringLiteral("#071327")));
            QTextLayout layout(label.text, font);
            layout.beginLayout();
            qreal height = 0;
            while (true)
            {
                auto line = layout.createLine();
                if (!line.isValid())
                    break;
                line.setLineWidth(100000.0);
                line.setPosition(QPointF(0, height));
                height += line.height();
            }
            layout.endLayout();
            node->addTextLayout(QPointF(), &layout);
            it = root->entries.emplace(label.id, BuildingLabelNode::Entry{node, label.text, height}).first;
        }
        QMatrix4x4 matrix;
        matrix.translate(x + 10, y - it->second.height / 2);
        it->second.node->setMatrix(matrix);
        if (!it->second.node->parent())
            root->appendChildNode(it->second.node);
    }
    return root;
}
