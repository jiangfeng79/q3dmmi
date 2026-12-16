#ifndef SCENEGRAPHGEOMETRY_H
#define SCENEGRAPHGEOMETRY_H

#include <QSGGeometry>

#include <vector>

class QSGNode;

QSGNode* createSceneGraphGeometry(const std::vector<QSGGeometry::ColoredPoint2D>& vertices,
                                  QSGGeometry::DrawingMode mode, qreal lineWidth);

#endif
