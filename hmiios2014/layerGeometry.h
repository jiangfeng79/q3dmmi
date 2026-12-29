#ifndef LAYERGEOMETRY_H
#define LAYERGEOMETRY_H

#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Renderable geometry produced by a layer parser.
//
// A parser turns a raw input layer (shapefile + dbf, or anything else) into a
// flat, render-ready description: polygons, lines and points, plus optional
// text labels. The renderer consumes this without knowing anything about the
// source file format.
// ---------------------------------------------------------------------------

// A single vertex in map space (x, y, depth).
struct Vertex
{
    float x;
    float y;
    float z;
};

// A text label positioned in WGS84 (longitude, latitude) space.
struct Label
{
    double longitude;
    double latitude;
    float angle;  // degrees in unrotated map space
    bool followsMapRotation = false;
    std::string text;
    int category = -1;  // index into LayerGeometry::categories
};

// Per-layer map properties (center, extent, scale, ...).
struct MapProperty
{
    MapProperty()
        : scale(0.0f),
          centerX(0.0f),
          centerY(0.0f),
          width(0.0f),
          height(0.0f),
          mapBuildScale(111319.4907777778f),
          totalNumberOfVertex(0)
    {
    }

    float scale;
    float centerX, centerY;
    float width, height;
    float mapBuildScale;
    int totalNumberOfVertex;
};

// The complete renderable output of a single layer.
struct LayerGeometry
{
    MapProperty property;

    // Flat vertex buffer (x, y, z) for all geometry, in draw order.
    std::vector<Vertex> vertices;

    // Optional per-vertex opacity for line geometry.
    std::vector<float> vertexOpacity;

    // Ring boundaries: ring i spans vertices [rings[i], rings[i + 1]).
    std::vector<int> rings;
    std::vector<int> renderType;  // SHPT_* type per ring

    // Optional feature categories: sorted names, and one index per ring (-1 if uncategorised).
    std::vector<std::string> categories;
    std::vector<int> ringCategory;

    std::vector<unsigned int> lineIndices;

    // Text labels for the layer.
    std::vector<Label> labels;

    void clear()
    {
        vertices.clear();
        vertexOpacity.clear();
        rings.clear();
        renderType.clear();
        categories.clear();
        ringCategory.clear();
        labels.clear();
        property.totalNumberOfVertex = 0;
    }
};

#endif  // LAYERGEOMETRY_H
