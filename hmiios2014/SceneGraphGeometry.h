#ifndef SCENEGRAPHGEOMETRY_H
#define SCENEGRAPHGEOMETRY_H

#include <QSGGeometry>

#include <vector>

class QSGNode;

// Vertex colors must be premultiplied RGBA.
QSGNode* createSceneGraphGeometry(const std::vector<QSGGeometry::ColoredPoint2D>& vertices,
                                  QSGGeometry::DrawingMode mode, qreal lineWidth);

// All vertices must have the same premultiplied RGBA color.
QSGNode* createIndexedLineGeometry(const std::vector<QSGGeometry::ColoredPoint2D>& vertices, qreal lineWidth);

#endif
