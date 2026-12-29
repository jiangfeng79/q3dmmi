#include "polygonTessellator.h"

#ifdef _WIN32
#include <windows.h>
#define TESS_CALL CALLBACK
#else
#define TESS_CALL
#endif

#ifdef __APPLE__
#include <OpenGL/glu.h>
#else
#include <GL/glu.h>
#endif

#include <array>
#include <cmath>
#include <deque>
#include <memory>
#include <stdexcept>
#include <string>

namespace
{
struct Tessellation
{
    std::vector<Vertex> triangles;
    std::deque<Vertex> combinedVertices;
    std::array<Vertex, 2> previous{};
    GLenum primitive = 0;
    GLenum error = 0;
    bool unsupportedPrimitive = false;
    size_t count = 0;
};

void TESS_CALL beginPrimitive(GLenum primitive, void* data)
{
    auto& result = *static_cast<Tessellation*>(data);
    result.primitive = primitive;
    result.count = 0;
    if (primitive != GL_TRIANGLES && primitive != GL_TRIANGLE_FAN && primitive != GL_TRIANGLE_STRIP)
        result.unsupportedPrimitive = true;
}

void TESS_CALL addVertex(void* vertexData, void* data)
{
    auto& result = *static_cast<Tessellation*>(data);
    const Vertex vertex = *static_cast<const Vertex*>(vertexData);
    if (result.primitive == GL_TRIANGLES)
    {
        result.triangles.push_back(vertex);
    }
    else if (result.count < 2)
    {
        result.previous[result.count] = vertex;
    }
    else if (result.primitive == GL_TRIANGLE_FAN)
    {
        result.triangles.insert(result.triangles.end(), {result.previous[0], result.previous[1], vertex});
        result.previous[1] = vertex;
    }
    else if (result.primitive == GL_TRIANGLE_STRIP)
    {
        if (result.count % 2 == 0)
            result.triangles.insert(result.triangles.end(), {result.previous[0], result.previous[1], vertex});
        else
            result.triangles.insert(result.triangles.end(), {result.previous[1], result.previous[0], vertex});
        result.previous[0] = result.previous[1];
        result.previous[1] = vertex;
    }
    ++result.count;
}

void TESS_CALL combineVertex(GLdouble coordinates[3], void* [4], GLfloat[4], void** output, void* data)
{
    auto& result = *static_cast<Tessellation*>(data);
    result.combinedVertices.push_back({static_cast<float>(coordinates[0]), static_cast<float>(coordinates[1]), 0.0f});
    *output = &result.combinedVertices.back();
}

void TESS_CALL tessellationError(GLenum error, void* data)
{
    static_cast<Tessellation*>(data)->error = error;
}
}  // namespace

std::vector<Vertex> triangulatePolygonRings(const std::vector<Vertex>& vertices,
                                            const std::vector<PolygonRingRange>& rings)
{
    using TessPtr = std::unique_ptr<GLUtesselator, decltype(&gluDeleteTess)>;
    TessPtr tessellator(gluNewTess(), &gluDeleteTess);
    if (!tessellator)
        throw std::runtime_error("Unable to allocate polygon tessellator");

    Tessellation result;
    gluTessCallback(tessellator.get(), GLU_TESS_BEGIN_DATA, reinterpret_cast<void(TESS_CALL*)()>(beginPrimitive));
    gluTessCallback(tessellator.get(), GLU_TESS_VERTEX_DATA, reinterpret_cast<void(TESS_CALL*)()>(addVertex));
    gluTessCallback(tessellator.get(), GLU_TESS_COMBINE_DATA, reinterpret_cast<void(TESS_CALL*)()>(combineVertex));
    gluTessCallback(tessellator.get(), GLU_TESS_ERROR_DATA, reinterpret_cast<void(TESS_CALL*)()>(tessellationError));
    gluTessProperty(tessellator.get(), GLU_TESS_WINDING_RULE, GLU_TESS_WINDING_ODD);
    gluTessNormal(tessellator.get(), 0.0, 0.0, 1.0);
    gluTessBeginPolygon(tessellator.get(), &result);
    for (const PolygonRingRange& ring : rings)
    {
        if (ring.start < 0 || ring.end > static_cast<int>(vertices.size()) || ring.end - ring.start < 3)
            continue;
        gluTessBeginContour(tessellator.get());
        for (int i = ring.start; i < ring.end; ++i)
        {
            const Vertex& vertex = vertices[i];
            if (!std::isfinite(vertex.x) || !std::isfinite(vertex.y))
                throw std::runtime_error("Polygon contains non-finite coordinates");
            GLdouble coordinates[3] = {vertex.x, vertex.y, 0.0};
            gluTessVertex(tessellator.get(), coordinates, const_cast<Vertex*>(&vertex));
        }
        gluTessEndContour(tessellator.get());
    }
    gluTessEndPolygon(tessellator.get());
    if (result.error != 0)
        throw std::runtime_error("Polygon tessellation failed with GLU error " + std::to_string(result.error));
    if (result.unsupportedPrimitive)
        throw std::runtime_error("Polygon tessellator returned an unsupported primitive");
    return result.triangles;
}
