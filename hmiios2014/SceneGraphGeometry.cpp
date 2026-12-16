#include "SceneGraphGeometry.h"

#include <QSGGeometryNode>
#include <QSGVertexColorMaterial>

#include <algorithm>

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
