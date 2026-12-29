#include "SceneGraphMapRenderer.h"

#include <QColor>
#include <QElapsedTimer>
#include <QFontMetricsF>
#include <QSet>
#include <QTextLayout>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

#include <shapefil.h>

#include <QSGGeometry>
#include <QSGSimpleRectNode>
#include <QSGTextNode>
#include <QSGTransformNode>

#include "MapLayer.h"
#include "SceneGraphGeometry.h"
#include "WaterMaterial.h"
#include "landUseColors.h"
#include "polygonTessellator.h"

namespace
{
class LayerGeometryNode;
constexpr int kFlightTrailColorIndex = 28;
constexpr int kBuildingColorIndex = 10;
constexpr int kMinorRoadColorIndex = 14;
constexpr float kCategoryFillAlpha = 0.7f;

class OverlayNode final : public QSGNode
{
public:
    struct TextSlot
    {
        QSGTextNode* node = nullptr;
        QString text;
        QFont font;
        QColor color;
        QPointF labelOffset;
    };
    std::vector<TextSlot> textSlots;
    QSet<QSGNode*> textNodes;
    size_t nextText = 0;
    QSGNode* cursor = nullptr;

    void place(QSGNode* node)
    {
        if (node->parent() != this || node->previousSibling() != cursor)
        {
            if (node->parent() == this)
                removeChildNode(node);
            if (cursor)
                insertChildNodeAfter(node, cursor);
            else
                prependChildNode(node);
        }
        cursor = node;
    }

    void deleteText(TextSlot& slot)
    {
        if (!slot.node)
            return;
        if (slot.node->parent() == this)
            removeChildNode(slot.node);
        textNodes.remove(slot.node);
        delete slot.node;
        slot.node = nullptr;
    }
};

struct SceneGraphRoot final : QSGNode
{
    explicit SceneGraphRoot(const QVector<MapLayer*>& layers, MapLayer* waterLayer);

    QSGSimpleRectNode* background = nullptr;
    QSGNode* waterBackground = nullptr;
    QSizeF waterBackgroundSize;
    QElapsedTimer waterClock;
    QSGTransformNode* mapTransform = nullptr;
    QSGNode* mainPass = nullptr;
    QSGNode* linePass = nullptr;
    QSGNode* overlay = nullptr;
    QVector<LayerGeometryNode*> mainLayers;
    QVector<LayerGeometryNode*> lineLayers;
};

const std::array<QColor, 41> kLayerColors = {
    QColor::fromRgbF(0.0, 0.5, 0.0, 1.0),       QColor::fromRgbF(0.0, 0.5, 0.0, 1.0),
    QColor::fromRgbF(0.9, 0.1, 0.2, 0.7),       QColor::fromRgbF(0.9, 0.1, 0.2, 0.7),
    QColor::fromRgbF(0.9, 0.1, 0.2, 0.6),       QColor::fromRgbF(0.0, 0.7, 0.0, 0.7),
    QColor::fromRgbF(0.35, 0.35, 0.35, 0.5),    QColor::fromRgbF(0.8, 0.4, 0.2, 0.7),
    QColor::fromRgbF(0.05, 0.12, 0.25, 1.0),    QColor::fromRgbF(0.8, 0.1, 0.4, 0.7),
    QColor::fromRgbF(0.1, 0.1, 0.1, 0.5),       QColor::fromRgbF(0.0, 0.0, 0.0, 0.0),
    QColor::fromRgbF(0.7, 0.7, 0.7, 0.5),       QColor::fromRgbF(0.0, 0.0, 0.0, 0.0),
    QColor::fromRgbF(0.9, 0.9, 0.1, 0.3),       QColor::fromRgbF(0.0, 0.0, 0.0, 0.0),
    QColor::fromRgbF(0.7, 0.7, 0.7, 0.7),       QColor::fromRgbF(0.2, 0.6, 0.1, 1.0),
    QColor::fromRgbF(0.1, 0.1, 0.2, 0.1),       QColor::fromRgbF(0.1, 0.1, 0.9, 0.7),
    QColor::fromRgbF(0.0, 1.0, 0.0, 0.6),       QColor::fromRgbF(0.24, 0.14, 0.08, 0.7),
    QColor::fromRgbF(0.0, 0.6, 0.0, 1.0),       QColor::fromRgbF(0.0, 0.0, 0.0, 0.0),
    QColor::fromRgbF(0.0, 0.0, 0.0, 0.0),       QColor::fromRgbF(0.0, 0.0, 0.0, 0.0),
    QColor::fromRgbF(1.0, 0.65, 0.0, 0.92),     QColor::fromRgbF(0.0, 0.0, 0.0, 0.0),
    QColor::fromRgbF(1.0, 0.65, 0.0, 0.5),      QColor::fromRgbF(0.0, 0.0, 0.0, 0.0),
    QColor::fromRgbF(0.0, 0.85, 0.85, 0.9),     QColor::fromRgbF(0.0, 0.0, 0.0, 0.0),
    QColor::fromRgbF(0.75, 0.0, 0.0, 0.7),      QColor::fromRgbF(0.0, 0.0, 0.0, 0.0),
    QColor::fromRgbF(0.15, 0.15, 0.8, 0.9),     QColor::fromRgbF(0.0, 0.0, 0.0, 0.0),
    QColor::fromRgbF(0.8, 0.15, 0.15, 0.9),     QColor::fromRgbF(0.0, 0.0, 0.0, 0.0),
    QColor::fromRgbF(1.0, 0.65, 0.0, 0.82),     QColor::fromRgbF(0.0, 0.0, 0.0, 0.0),
    QColor::fromRgbF(0.12, 0.36, 0.48, 0.9)};

int layerColorIndex(std::uint64_t id)
{
    int index = 0;
    while (id > 1)
    {
        id >>= 1;
        ++index;
    }
    return std::clamp(index, 0, static_cast<int>(kLayerColors.size()) - 1);
}

QSGGeometry::ColoredPoint2D coloredVertex(const Vertex& vertex, const QColor& color, float opacity = 1.0f)
{
    // Qt's vertex-color material expects premultiplied RGB, including vertex opacity.
    const int alpha = qBound(0, qRound(color.alpha() * opacity), 255);
    const QRgb rgba = qPremultiply(qRgba(color.red(), color.green(), color.blue(), alpha));
    QSGGeometry::ColoredPoint2D result;
    result.set(vertex.x, vertex.y, qRed(rgba), qGreen(rgba), qBlue(rgba), qAlpha(rgba));
    return result;
}

class LayerGeometryNode final : public QSGNode
{
public:
    LayerGeometryNode(MapLayer* layer, bool linePass, bool isWater)
        : m_layer(layer), m_linePass(linePass), m_isWater(isWater)
    {
    }

    void updateGeometry(qreal mapScale, bool waterEffect, float time, float pixelRatio)
    {
        const auto geometry = m_layer->geometry();
        const qreal normalizedScale = qMax(qAbs(mapScale), qreal(1e-6));
        const bool visible = m_layer->isVisible() && (m_linePass || !geometry->vertices.empty());
        if (visible && (m_geometry != geometry || (m_scaleDependent && !qFuzzyCompare(m_geometryScale, normalizedScale))
                        || (m_isWater && m_waterEffect != waterEffect)
                        || m_filterRevision != m_layer->filterRevision()))
        {
            removeChildren();
            m_geometry = geometry;
            m_filterRevision = m_layer->filterRevision();
            m_geometryScale = normalizedScale;
            m_waterEffect = waterEffect;
            buildGeometry(*geometry, normalizedScale, time, pixelRatio);
        }
        if (visible && m_waterGeometry)
            updateWaterMaterial(m_waterGeometry, time, pixelRatio);
        if (m_visible != visible)
        {
            m_visible = visible;
            markDirty(QSGNode::DirtySubtreeBlocked);
        }
    }

    bool isSubtreeBlocked() const override
    {
        return !m_visible;
    }

private:
    void removeChildren()
    {
        m_waterGeometry = nullptr;
        while (QSGNode* child = firstChild())
        {
            removeChildNode(child);
            delete child;
        }
    }

    void buildGeometry(const LayerGeometry& geometry, qreal mapScale, float time, float pixelRatio)
    {
        m_scaleDependent = false;
        const int colorIndex = layerColorIndex(m_layer->id());
        const QColor color = kLayerColors[static_cast<size_t>(colorIndex)];
        std::vector<QSGGeometry::ColoredPoint2D> fillVertices;
        std::vector<QSGGeometry::ColoredPoint2D> lineVertices;
        std::vector<QSGGeometry::ColoredPoint2D> pointVertices;
        const int ringCount = std::min(static_cast<int>(geometry.renderType.size()),
                                       static_cast<int>(geometry.rings.size()) - 1);
        const bool fillPolygons = m_layer->fillMode() != MapLayer::FillMode::None;

        for (int ring = 0; ring < ringCount; ++ring)
        {
            const int start = geometry.rings[ring];
            const int end = geometry.rings[ring + 1];
            if (start < 0 || end <= start || end > static_cast<int>(geometry.vertices.size()))
            {
                continue;
            }

            const int type = geometry.renderType[ring];
            if (type == SHPT_ARC)
            {
                if (!m_linePass)
                {
                    continue;
                }
                for (int i = start + 1; i < end; ++i)
                {
                    const float firstOpacity = geometry.vertexOpacity.empty() ? 1.0f : geometry.vertexOpacity[i - 1];
                    const float secondOpacity = geometry.vertexOpacity.empty() ? 1.0f : geometry.vertexOpacity[i];
                    const Vertex& first = geometry.vertices[i - 1];
                    const Vertex& second = geometry.vertices[i];
                    if (colorIndex == kFlightTrailColorIndex)
                    {
                        m_scaleDependent = true;
                        const qreal dx = second.x - first.x;
                        const qreal dy = second.y - first.y;
                        const qreal length = qSqrt(dx * dx + dy * dy);
                        if (length <= 0)
                            continue;
                        // Qt Quick vertex colors are premultiplied; expand the trail to two screen pixels.
                        const float nx = static_cast<float>(-dy / (length * mapScale));
                        const float ny = static_cast<float>(dx / (length * mapScale));
                        const auto point = [&color, nx, ny](const Vertex& v, float side, float opacity) {
                            return coloredVertex(Vertex{v.x + side * nx, v.y + side * ny, v.z}, color, opacity);
                        };
                        const auto a = point(first, 1, firstOpacity);
                        const auto b = point(first, -1, firstOpacity);
                        const auto c = point(second, 1, secondOpacity);
                        const auto d = point(second, -1, secondOpacity);
                        fillVertices.insert(fillVertices.end(), {a, b, c, c, b, d});
                    }
                    else
                    {
                        lineVertices.push_back(coloredVertex(first, color, firstOpacity));
                        lineVertices.push_back(coloredVertex(second, color, secondOpacity));
                    }
                }
            }
            else if (!m_linePass && type == SHPT_POINT)
            {
                m_scaleDependent = true;
                const qreal radius = 3.5 / mapScale;
                constexpr int segments = 12;
                for (int i = start; i < end; ++i)
                {
                    const Vertex& center = geometry.vertices[i];
                    for (int segment = 0; segment < segments; ++segment)
                    {
                        const qreal a0 = qreal(segment) * 6.28318530717958647692 / segments;
                        const qreal a1 = qreal(segment + 1) * 6.28318530717958647692 / segments;
                        pointVertices.push_back(coloredVertex(center, color));
                        pointVertices.push_back(coloredVertex(
                            Vertex{static_cast<float>(center.x + qCos(a0) * radius),
                                   static_cast<float>(center.y + qSin(a0) * radius), center.z},
                            color));
                        pointVertices.push_back(coloredVertex(
                            Vertex{static_cast<float>(center.x + qCos(a1) * radius),
                                   static_cast<float>(center.y + qSin(a1) * radius), center.z},
                            color));
                    }
                }
            }
            else if (!m_linePass && type == SHPT_POLYGON)
            {
                if (!fillPolygons)
                {
                    for (int i = start + 1; i < end; ++i)
                    {
                        lineVertices.push_back(coloredVertex(geometry.vertices[i - 1], color));
                        lineVertices.push_back(coloredVertex(geometry.vertices[i], color));
                    }
                }
            }
        }

        if (!m_linePass && fillPolygons)
        {
            std::vector<PolygonRingRange> polygonRings;
            const bool subtractHoles = m_layer->fillMode() == MapLayer::FillMode::Substract;
            std::vector<QColor> categoryColors;
            std::vector<bool> categoryHidden;
            for (size_t category = 0; category < geometry.categories.size(); ++category)
            {
                QColor categoryColor = landUseTypeColor(static_cast<int>(category));
                categoryColor.setAlphaF(kCategoryFillAlpha);
                categoryColors.push_back(categoryColor);
                categoryHidden.push_back(
                    m_layer->hiddenCategories().contains(QString::fromStdString(geometry.categories[category])));
            }
            for (int ring = 0; ring < ringCount; ++ring)
            {
                if (geometry.renderType[ring] != SHPT_POLYGON)
                {
                    continue;
                }

                const int start = geometry.rings[ring];
                const int end = geometry.rings[ring + 1];
                if (start < 0 || end <= start || end > static_cast<int>(geometry.vertices.size()))
                {
                    continue;
                }

                if (subtractHoles)
                {
                    polygonRings.push_back({start, end});
                    continue;
                }

                const int category = ring < static_cast<int>(geometry.ringCategory.size())
                                         ? geometry.ringCategory[ring]
                                         : -1;
                const bool categorised = category >= 0 && category < static_cast<int>(categoryColors.size());
                if (categorised && categoryHidden[category])
                    continue;
                const QColor& fillColor = categorised ? categoryColors[category] : color;
                const std::vector<Vertex> ringFill =
                    triangulatePolygonRings(geometry.vertices, {{start, end}});
                for (const Vertex& vertex : ringFill)
                {
                    fillVertices.push_back(coloredVertex(vertex, fillColor));
                }
            }

            if (subtractHoles)
            {
                const std::vector<Vertex> fill =
                    triangulatePolygonRings(geometry.vertices, polygonRings);
                for (const Vertex& vertex : fill)
                {
                    fillVertices.push_back(coloredVertex(vertex, color));
                }
            }
        }

        if (m_linePass)
        {
            if (auto* node = createSceneGraphGeometry(fillVertices, QSGGeometry::DrawTriangles, 1.0))
                appendChildNode(node);
            qreal width = 0.6;
            if (colorIndex == 20)
                width = 1.2;
            else if (colorIndex == 28 || colorIndex == 30 || colorIndex == 32)
                width = 1.0;
            if (auto* node = colorIndex == kMinorRoadColorIndex && geometry.vertexOpacity.empty()
                                ? createIndexedLineGeometry(lineVertices, width)
                                : createSceneGraphGeometry(lineVertices, QSGGeometry::DrawLines, width))
                appendChildNode(node);
        }
        else
        {
            if (auto* node = createSceneGraphGeometry(fillVertices, QSGGeometry::DrawTriangles, 1.0))
            {
                if (m_isWater && m_waterEffect)
                {
                    applyWaterMaterial(node, time, pixelRatio);
                    m_waterGeometry = node;
                }
                appendChildNode(node);
            }
            if (auto* node = colorIndex == kBuildingColorIndex ? createIndexedLineGeometry(lineVertices, 0.6)
                                                              : createSceneGraphGeometry(lineVertices, QSGGeometry::DrawLines, 0.6))
                appendChildNode(node);
            if (auto* node = createSceneGraphGeometry(pointVertices, QSGGeometry::DrawTriangles, 1.0))
                appendChildNode(node);
        }
    }

    MapLayer* m_layer;
    bool m_linePass = false;
    bool m_isWater = false;
    bool m_waterEffect = false;
    bool m_visible = false;
    bool m_scaleDependent = false;
    qreal m_geometryScale = 0.0;
    int m_filterRevision = 0;
    std::shared_ptr<const LayerGeometry> m_geometry;
    QSGNode* m_waterGeometry = nullptr;
};

SceneGraphRoot::SceneGraphRoot(const QVector<MapLayer*>& layers, MapLayer* waterLayer)
{
    background = new QSGSimpleRectNode;
    background->setColor(QColor::fromRgbF(0.05, 0.12, 0.25, 1.0));
    appendChildNode(background);
    waterBackground = new QSGNode;
    appendChildNode(waterBackground);
    waterClock.start();

    mapTransform = new QSGTransformNode;
    appendChildNode(mapTransform);
    mainPass = new QSGNode;
    linePass = new QSGNode;
    mapTransform->appendChildNode(mainPass);
    mapTransform->appendChildNode(linePass);

    overlay = new OverlayNode;
    appendChildNode(overlay);

    for (MapLayer* layer : layers)
    {
        auto* mainLayer = new LayerGeometryNode(layer, false, layer == waterLayer);
        auto* lineLayer = new LayerGeometryNode(layer, true, false);
        mainPass->appendChildNode(mainLayer);
        linePass->appendChildNode(lineLayer);
        mainLayers.append(mainLayer);
        lineLayers.append(lineLayer);
    }
}
}

QSGNode* SceneGraphMapRenderer::update(QSGNode* oldNode, const QVector<MapLayer*>& layers, MapLayer* waterLayer,
                                       const QSizeF& size, const QMatrix4x4& mapMatrix, qreal mapScale,
                                       bool waterEffect, qreal pixelRatio)
{
    auto* root = static_cast<SceneGraphRoot*>(oldNode);
    if (!root)
    {
        root = new SceneGraphRoot(layers, waterLayer);
    }
    root->background->setRect(QRectF(QPointF(0, 0), size));
    const float time = static_cast<float>(root->waterClock.elapsed() / 1000.0);
    const float deviceScale = static_cast<float>(pixelRatio);
    if ((!waterEffect || root->waterBackgroundSize != size) && root->waterBackground->firstChild())
    {
        QSGNode* child = root->waterBackground->firstChild();
        root->waterBackground->removeChildNode(child);
        delete child;
    }
    if (waterEffect && !root->waterBackground->firstChild())
    {
        const QColor waterColor = kLayerColors[8];
        const Vertex topLeft{0, 0, 0};
        const Vertex topRight{static_cast<float>(size.width()), 0, 0};
        const Vertex bottomLeft{0, static_cast<float>(size.height()), 0};
        const Vertex bottomRight{static_cast<float>(size.width()), static_cast<float>(size.height()), 0};
        const std::vector<QSGGeometry::ColoredPoint2D> vertices = {
            coloredVertex(topLeft, waterColor), coloredVertex(topRight, waterColor), coloredVertex(bottomRight, waterColor),
            coloredVertex(topLeft, waterColor), coloredVertex(bottomRight, waterColor), coloredVertex(bottomLeft, waterColor)};
        QSGNode* node = createSceneGraphGeometry(vertices, QSGGeometry::DrawTriangles, 1.0);
        applyWaterMaterial(node, time, deviceScale);
        root->waterBackground->appendChildNode(node);
        root->waterBackgroundSize = size;
    }
    if (QSGNode* node = root->waterBackground->firstChild())
        updateWaterMaterial(node, time, deviceScale);
    root->mapTransform->setMatrix(mapMatrix);
    for (LayerGeometryNode* node : root->mainLayers)
    {
        node->updateGeometry(mapScale, waterEffect, time, deviceScale);
    }
    for (LayerGeometryNode* node : root->lineLayers)
    {
        node->updateGeometry(mapScale, waterEffect, time, deviceScale);
    }
    return root;
}

QColor SceneGraphMapRenderer::layerColor(int index)
{
    return kLayerColors[static_cast<size_t>(std::clamp(index, 0, static_cast<int>(kLayerColors.size()) - 1))];
}

QSGNode* SceneGraphMapRenderer::overlayNode(QSGNode* root)
{
    return static_cast<SceneGraphRoot*>(root)->overlay;
}

void SceneGraphMapRenderer::clearOverlay(QSGNode* overlay)
{
    while (QSGNode* child = overlay->firstChild())
    {
        overlay->removeChildNode(child);
        delete child;
    }
    auto* cache = static_cast<OverlayNode*>(overlay);
    cache->textSlots.clear();
    cache->textNodes.clear();
    cache->nextText = 0;
    cache->cursor = nullptr;
}

void SceneGraphMapRenderer::beginOverlay(QSGNode* overlay)
{
    auto* cache = static_cast<OverlayNode*>(overlay);
    for (QSGNode* child = overlay->firstChild(); child;)
    {
        QSGNode* next = child->nextSibling();
        if (!cache->textNodes.contains(child))
        {
            overlay->removeChildNode(child);
            delete child;
        }
        child = next;
    }
    cache->nextText = 0;
    cache->cursor = nullptr;
}

void SceneGraphMapRenderer::endOverlay(QSGNode* overlay)
{
    auto* cache = static_cast<OverlayNode*>(overlay);
    while (cache->textSlots.size() > cache->nextText)
    {
        cache->deleteText(cache->textSlots.back());
        cache->textSlots.pop_back();
    }
}

void SceneGraphMapRenderer::addRect(QSGNode* overlay, const QRectF& rect, const QColor& color)
{
    static_cast<OverlayNode*>(overlay)->place(new QSGSimpleRectNode(rect, color));
}

void SceneGraphMapRenderer::addText(QSGNode* overlay, QQuickWindow* window, const QPointF& position,
                                    const QString& text, const QFont& font, const QColor& color, qreal angle,
                                    TextAnchor anchor)
{
    if (text.isEmpty() || !window)
    {
        return;
    }

    auto* cache = static_cast<OverlayNode*>(overlay);
    if (cache->nextText == cache->textSlots.size())
        cache->textSlots.emplace_back();
    auto& slot = cache->textSlots[cache->nextText++];
    if (!slot.node || slot.text != text || slot.font != font || slot.color != color)
    {
        cache->deleteText(slot);
        QTextLayout layout(text, font);
        layout.beginLayout();
        QTextLine line = layout.createLine();
        line.setLineWidth(100000.0);
        layout.endLayout();

        slot.node = window->createTextNode();
        slot.text = text;
        slot.font = font;
        slot.color = color;
        const QFontMetricsF metrics(font);
        slot.labelOffset = QPointF(-line.horizontalAdvance() / 2.0, -metrics.descent() - 8.0);
        slot.node->setColor(color);
        slot.node->addTextLayout(QPointF(0, -metrics.ascent()), &layout);
        cache->textNodes.insert(slot.node);
    }
    if (anchor == TextAnchor::AboveCenter)
    {
        angle = std::remainder(angle, 360.0);
        if (angle > 90.0)
            angle -= 180.0;
        else if (angle < -90.0)
            angle += 180.0;
    }
    QMatrix4x4 matrix;
    matrix.translate(position.x(), position.y());
    matrix.rotate(angle, 0.0f, 0.0f, 1.0f);
    if (anchor == TextAnchor::AboveCenter)
        matrix.translate(slot.labelOffset.x(), slot.labelOffset.y());
    slot.node->setMatrix(matrix);
    cache->place(slot.node);
}

void SceneGraphMapRenderer::addPolyline(QSGNode* overlay, const QVector<QPointF>& points, const QColor& color,
                                       qreal lineWidth)
{
    if (points.size() < 2)
    {
        return;
    }

    std::vector<QSGGeometry::ColoredPoint2D> vertices;
    vertices.reserve(static_cast<size_t>((points.size() - 1) * 2));
    for (qsizetype i = 1; i < points.size(); ++i)
    {
        Vertex first{static_cast<float>(points[i - 1].x()), static_cast<float>(points[i - 1].y()), 0.0f};
        Vertex second{static_cast<float>(points[i].x()), static_cast<float>(points[i].y()), 0.0f};
        vertices.push_back(coloredVertex(first, color));
        vertices.push_back(coloredVertex(second, color));
    }
    if (auto* node = createSceneGraphGeometry(vertices, QSGGeometry::DrawLines, lineWidth))
    {
        static_cast<OverlayNode*>(overlay)->place(node);
    }
}

void SceneGraphMapRenderer::addPolygon(QSGNode* overlay, const QVector<QPointF>& points, const QColor& color)
{
    if (points.size() < 3)
    {
        return;
    }

    std::vector<QSGGeometry::ColoredPoint2D> vertices;
    vertices.reserve(static_cast<size_t>((points.size() - 2) * 3));
    for (qsizetype i = 1; i + 1 < points.size(); ++i)
    {
        for (const QPointF& point : {points[0], points[i], points[i + 1]})
        {
            Vertex vertex{static_cast<float>(point.x()), static_cast<float>(point.y()), 0.0f};
            vertices.push_back(coloredVertex(vertex, color));
        }
    }
    if (auto* node = createSceneGraphGeometry(vertices, QSGGeometry::DrawTriangles, 1.0))
    {
        static_cast<OverlayNode*>(overlay)->place(node);
    }
}

void SceneGraphMapRenderer::addPoints(QSGNode* overlay, const QVector<QPointF>& points, const QColor& color,
                                     qreal pointSize)
{
    std::vector<QSGGeometry::ColoredPoint2D> vertices;
    constexpr int segments = 12;
    vertices.reserve(static_cast<size_t>(points.size() * segments * 3));
    for (const QPointF& point : points)
    {
        Vertex center{static_cast<float>(point.x()), static_cast<float>(point.y()), 0.0f};
        for (int segment = 0; segment < segments; ++segment)
        {
            const qreal a0 = qreal(segment) * 6.28318530717958647692 / segments;
            const qreal a1 = qreal(segment + 1) * 6.28318530717958647692 / segments;
            vertices.push_back(coloredVertex(center, color));
            vertices.push_back(coloredVertex(
                Vertex{static_cast<float>(point.x() + qCos(a0) * pointSize / 2.0),
                       static_cast<float>(point.y() + qSin(a0) * pointSize / 2.0), 0.0f},
                color));
            vertices.push_back(coloredVertex(
                Vertex{static_cast<float>(point.x() + qCos(a1) * pointSize / 2.0),
                       static_cast<float>(point.y() + qSin(a1) * pointSize / 2.0), 0.0f},
                color));
        }
    }
    if (auto* node = createSceneGraphGeometry(vertices, QSGGeometry::DrawTriangles, 1.0))
    {
        static_cast<OverlayNode*>(overlay)->place(node);
    }
}
