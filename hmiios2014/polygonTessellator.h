#ifndef POLYGON_TESSELLATOR_H
#define POLYGON_TESSELLATOR_H

#include <vector>

#include "layerGeometry.h"

struct PolygonRingRange
{
    int start;
    int end;
};

std::vector<Vertex> triangulatePolygonRings(const std::vector<Vertex>& vertices,
                                            const std::vector<PolygonRingRange>& rings);

#endif  // POLYGON_TESSELLATOR_H
