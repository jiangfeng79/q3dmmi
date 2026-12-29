#include "SceneGraphGeometry.h"

#include <QSGFlatColorMaterial>
#include <QSGGeometryNode>
#include <QSGVertexColorMaterial>

#include <algorithm>

QSGNode* createIndexedLineGeometry(const std::vector<QSGGeometry::ColoredPoint2D>& vertices, qreal lineWidth)
{
    if (vertices.empty())
        return nullptr;
    Q_ASSERT(vertices.size() % 2 == 0);
    const auto& color = vertices.front();
    Q_ASSERT(color.r <= color.a && color.g <= color.a && color.b <= color.a);
    auto* root = new QSGNode;
    size_t first = 0;
    while (first + 1 < vertices.size())
    {
        std::vector<QSGGeometry::Point2D> points;
        std::vector<quint16> indices;
        points.reserve(65532);
        indices.reserve(131064);
        while (first + 1 < vertices.size() && points.size() <= 65530)
        {
            const auto& a = vertices[first];
            const auto& b = vertices[first + 1];
            Q_ASSERT(a.r == color.r && a.g == color.g && a.b == color.b && a.a == color.a);
            Q_ASSERT(b.r == color.r && b.g == color.g && b.b == color.b && b.a == color.a);
            if (points.empty() || points.back().x != a.x || points.back().y != a.y)
                points.push_back({a.x, a.y});
            indices.push_back(static_cast<quint16>(points.size() - 1));
            points.push_back({b.x, b.y});
            indices.push_back(static_cast<quint16>(points.size() - 1));
            first += 2;
        }
        auto* node = new QSGGeometryNode;
        auto* geometry = new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), static_cast<int>(points.size()),
                                         static_cast<int>(indices.size()));
        geometry->setDrawingMode(QSGGeometry::DrawLines);
        geometry->setLineWidth(static_cast<float>(lineWidth));
        geometry->setVertexDataPattern(QSGGeometry::StaticPattern);
        geometry->setIndexDataPattern(QSGGeometry::StaticPattern);
        std::copy(points.begin(), points.end(), geometry->vertexDataAsPoint2D());
        std::copy(indices.begin(), indices.end(), geometry->indexDataAsUShort());
        node->setGeometry(geometry);
        node->setFlag(QSGNode::OwnsGeometry);
        auto* material = new QSGFlatColorMaterial;
        // Vertex-color shaders consume premultiplied bytes; QColor expects straight RGB.
        material->setColor(color.a == 0 ? QColor(Qt::transparent)
                                        : QColor::fromRgbF(qreal(color.r) / color.a, qreal(color.g) / color.a,
                                                           qreal(color.b) / color.a, qreal(color.a) / 255));
        node->setMaterial(material);
        node->setFlag(QSGNode::OwnsMaterial);
        root->appendChildNode(node);
    }
    return root;
}

QSGNode* createSceneGraphGeometry(const std::vector<QSGGeometry::ColoredPoint2D>& vertices,
                                  QSGGeometry::DrawingMode mode, qreal lineWidth)
{
    if (vertices.empty())
        return nullptr;

    Q_ASSERT(mode == QSGGeometry::DrawTriangles || mode == QSGGeometry::DrawLines || mode == QSGGeometry::DrawPoints);
    // Qt may merge geometry using 16-bit indices; a single node must fit in one draw set.
    constexpr size_t maxVertices = 65532;
    auto* root = new QSGNode;
    for (size_t first = 0; first < vertices.size(); first += maxVertices)
    {
        const size_t count = std::min(maxVertices, vertices.size() - first);
        auto* node = new QSGGeometryNode;
        auto* geometry = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), static_cast<int>(count));
        geometry->setDrawingMode(mode);
        geometry->setLineWidth(static_cast<float>(lineWidth));
        geometry->setVertexDataPattern(QSGGeometry::StaticPattern);
        std::copy_n(vertices.data() + first, count, geometry->vertexDataAsColoredPoint2D());
        node->setGeometry(geometry);
        node->setFlag(QSGNode::OwnsGeometry);
        node->setMaterial(new QSGVertexColorMaterial);
        node->setFlag(QSGNode::OwnsMaterial);
        root->appendChildNode(node);
    }
    return root;
}
