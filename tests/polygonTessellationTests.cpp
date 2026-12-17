#include "polygonTessellator.h"
#include "SceneGraphGeometry.h"
#include "SceneGraphMapRenderer.h"
#include "WaterMaterial.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <utility>
#include <vector>

#include <QSGGeometryNode>
#include <QSGTransformNode>
#include <QSGFlatColorMaterial>

#ifdef POLYGON_TESSELLATION_MAP_TEST
#include <QGuiApplication>
#include <QImage>
#include <QOpenGLContext>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QElapsedTimer>
#include <QThread>
#include <QEventLoop>
#include <QTimer>

#include "layerParser.h"
#endif

namespace
{
void require(bool condition, const char* message)
{
    if (!condition)
    {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

double triangleArea(const Vertex& a, const Vertex& b, const Vertex& c)
{
    return std::abs((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x)) / 2.0;
}

double totalArea(const std::vector<Vertex>& triangles)
{
    require(triangles.size() % 3 == 0, "Tessellator output must contain complete triangles");
    double area = 0;
    for (size_t i = 0; i < triangles.size(); i += 3)
    {
        area += triangleArea(triangles[i], triangles[i + 1], triangles[i + 2]);
    }
    return area;
}

Vertex vertex(float x, float y)
{
    return {x, y, 0.0f};
}

void testSceneGraphGeometryChunks()
{
    for (const auto mode : {QSGGeometry::DrawTriangles, QSGGeometry::DrawLines})
    {
        std::vector<QSGGeometry::ColoredPoint2D> vertices(65538);
        for (size_t i = 0; i < vertices.size(); ++i)
            vertices[i].set(static_cast<float>(i), 0, 255, 255, 255, 255);
        std::unique_ptr<QSGNode> root(createSceneGraphGeometry(vertices, mode, 1.0));
        size_t offset = 0;
        size_t nodes = 0;
        for (QSGNode* child = root->firstChild(); child; child = child->nextSibling())
        {
            const auto* geometry = static_cast<QSGGeometryNode*>(child)->geometry();
            const size_t count = geometry->vertexCount();
            require(count <= 65534 && count % (mode == QSGGeometry::DrawTriangles ? 3 : 2) == 0,
                    "Scene-graph chunks must fit 16-bit indices and preserve primitives");
            require(geometry->vertexDataAsColoredPoint2D()[0].x == static_cast<float>(offset),
                    "Scene-graph chunks must preserve vertex order");
            offset += count;
            ++nodes;
        }
        require(offset == vertices.size() && nodes > 1, "Large scene-graph geometry must be split");
    }
}

void testIndexedLines()
{
    std::vector<QSGGeometry::ColoredPoint2D> edges;
    for (int i = 0; i < 70000; ++i)
    {
        QSGGeometry::ColoredPoint2D a, b;
        a.set(float(i % 100), 0, 80, 80, 80, 128);
        b.set(float((i + 1) % 100), 0, 80, 80, 80, 128);
        edges.insert(edges.end(), {a, b});
    }
    QSGGeometry::ColoredPoint2D a, b;
    a.set(-10000, -10000, 80, 80, 80, 128);
    b.set(-10000, -9990, 80, 80, 80, 128);
    edges.insert(edges.end(), {a, b});
    std::unique_ptr<QSGNode> root(createIndexedLineGeometry(edges, 0.6));
    size_t segmentCount = 0, vertexCount = 0;
    for (QSGNode* child = root->firstChild(); child; child = child->nextSibling())
    {
        const auto* geometry = static_cast<QSGGeometryNode*>(child)->geometry();
        require(geometry->vertexCount() <= 65532, "Indexed chunks must fit Qt's 16-bit batch indices");
        const auto* points = geometry->vertexDataAsPoint2D();
        const auto* indices = geometry->indexDataAsUShort();
        for (int i = 0; i < geometry->indexCount(); i += 2)
        {
            require(indices[i] < geometry->vertexCount() && indices[i + 1] < geometry->vertexCount(),
                    "Every line index must reference a vertex");
            const auto& first = points[indices[i]];
            const auto& second = points[indices[i + 1]];
            const size_t offset = segmentCount * 2 + static_cast<size_t>(i);
            require(first.x == edges[offset].x && first.y == edges[offset].y
                        && second.x == edges[offset + 1].x && second.y == edges[offset + 1].y,
                    "Indexed chunks must preserve complete edges in order without joining separate lines");
        }
        const auto* material = static_cast<QSGFlatColorMaterial*>(static_cast<QSGGeometryNode*>(child)->material());
        require(material->color().alpha() == 128
                    && qRound(material->color().redF() * material->color().alpha()) == 80,
                "Indexed lines must retain premultiplied color and opacity");
        segmentCount += geometry->indexCount() / 2;
        vertexCount += geometry->vertexCount();
    }
    require(segmentCount == edges.size() / 2 && vertexCount < edges.size() * 0.51,
            "Indexed outlines must retain every edge and halve vertices for connected lines");
    require(createIndexedLineGeometry({}, 0.6) == nullptr, "Empty outlines must not create a geometry subtree");
}

void appendFanTriangles(const std::vector<Vertex>& source, int start, int end, std::vector<Vertex>& vertices,
                        std::vector<PolygonRingRange>& triangles)
{
    if (end - start < 3)
    {
        return;
    }

    const Vertex& origin = source[start];
    for (int i = start + 1; i + 1 < end; ++i)
    {
        const int triangleStart = static_cast<int>(vertices.size());
        vertices.insert(vertices.end(), {origin, source[i], source[i + 1], origin});
        triangles.push_back({triangleStart, triangleStart + 4});
    }
}

#ifdef POLYGON_TESSELLATION_MAP_TEST
class StaticLineMeshItem : public QQuickItem
{
public:
    explicit StaticLineMeshItem(const std::vector<QSGGeometry::ColoredPoint2D>& edges) : m_edges(edges)
    {
        setFlag(ItemHasContents);
    }
    bool indexed = false;
    qreal scale = 0.041472;
    qreal angle = 0;
    size_t vertexCount = 0;
    size_t bufferBytes = 0;
    size_t nodeCount = 0;
    int builds = 0;

    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) override
    {
        if (oldNode && indexed != m_builtIndexed)
        {
            delete oldNode;
            oldNode = nullptr;
        }
        if (!oldNode)
        {
            auto* transform = new QSGTransformNode;
            transform->appendChildNode(indexed ? createIndexedLineGeometry(m_edges, 0.6)
                                               : createSceneGraphGeometry(m_edges, QSGGeometry::DrawLines, 0.6));
            oldNode = transform;
            m_builtIndexed = indexed;
            ++builds;
        }
        QMatrix4x4 matrix;
        matrix.translate(width() / 2, height() / 2);
        matrix.scale(scale, -scale);
        matrix.rotate(angle, 0, 0, 1);
        static_cast<QSGTransformNode*>(oldNode)->setMatrix(matrix);
        QSGNode* mesh = oldNode->firstChild();
        vertexCount = 0;
        bufferBytes = 0;
        nodeCount = 0;
        for (QSGNode* child = mesh->firstChild(); child; child = child->nextSibling())
        {
            const auto* geometry = static_cast<QSGGeometryNode*>(child)->geometry();
            vertexCount += geometry->vertexCount();
            bufferBytes += geometry->vertexCount() * geometry->sizeOfVertex()
                           + geometry->indexCount() * geometry->sizeOfIndex();
            ++nodeCount;
        }
        return oldNode;
    }

private:
    const std::vector<QSGGeometry::ColoredPoint2D>& m_edges;
    bool m_builtIndexed = false;
};

bool testStaticLineRendering(bool minorRoads)
{
    const char* name = minorRoads ? "Minor roads" : "Buildings";
    QOpenGLContext context;
    if (!context.create())
    {
        std::fprintf(stderr, "Skipping %s benchmark: no OpenGL context\n", name);
        return false;
    }
    ShapefileLayerParser coast(QStringLiteral("hmiios2014/sgMap/singapore"));
    LayerParser::Options options;
    options.baseProperty = coast.parseBase().property;
    ShapefileLayerParser parser(minorRoads ? QStringLiteral("hmiios2014/sgMap/singapore.osm-minorroads")
                                          : QStringLiteral("hmiios2014/sgMap/singapore.osm-buildings"));
    const LayerGeometry geometry = parser.parse(options);
    std::vector<QSGGeometry::ColoredPoint2D> edges;
    const QColor color = SceneGraphMapRenderer::layerColor(minorRoads ? 14 : 10);
    for (size_t ring = 0; ring + 1 < geometry.rings.size(); ++ring)
    {
        if (ring >= geometry.renderType.size()
            || geometry.renderType[ring] != (minorRoads ? SHPT_ARC : SHPT_POLYGON))
            continue;
        for (int i = geometry.rings[ring] + 1; i < geometry.rings[ring + 1]; ++i)
            for (int index : {i - 1, i})
            {
                QSGGeometry::ColoredPoint2D point;
                const int alpha = color.alpha();
                point.set(geometry.vertices[index].x, geometry.vertices[index].y,
                          qRound(color.red() * alpha / 255.0),
                          qRound(color.green() * alpha / 255.0),
                          qRound(color.blue() * alpha / 255.0), alpha);
                edges.push_back(point);
            }
    }
    require(!edges.empty(), "Static line benchmark requires the real dataset");
    QQuickWindow window;
    window.setColor(QColor::fromRgbF(0.05, 0.12, 0.25));
    QSurfaceFormat format = window.format();
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setVersion(3, 3);
    format.setSamples(4);
    format.setDepthBufferSize(24);
    format.setStencilBufferSize(8);
    format.setSwapInterval(0);
    window.setFormat(format);
    window.setPosition(100, 100);
    window.resize(1280, 768);
    auto* item = new StaticLineMeshItem(edges);
    item->setParentItem(window.contentItem());
    item->setSize(QSizeF(1280, 768));
    window.show();
    QElapsedTimer exposure;
    exposure.start();
    while (!window.isExposed() && exposure.elapsed() < 3000)
    {
        QGuiApplication::processEvents();
        QThread::msleep(10);
    }
    if (!window.isExposed())
    {
        std::fprintf(stderr, "Skipping cached %s benchmark: window cannot be exposed\n", name);
        return false;
    }
    for (qreal scale : {0.041472, 0.2})
    {
        QImage reference;
        for (bool indexed : {false, true})
        {
            item->indexed = indexed;
            item->scale = scale;
            item->angle = 13;
            item->update();
            const QImage image = window.grabWindow().convertToFormat(QImage::Format_RGB32);
            require(!image.isNull(), "Static line benchmark must render an image");
            if (window.rendererInterface()->graphicsApi() != QSGRendererInterface::OpenGL)
            {
                std::fprintf(stderr, "Skipping %s benchmark: no OpenGL scene graph\n", name);
                return false;
            }
            if (!indexed)
                reference = image;
            else
            {
                size_t differences = 0, coverage = 0;
                for (int y = 0; y < image.height(); ++y)
                    for (int x = 0; x < image.width(); ++x)
                    {
                        const QRgb expected = reference.pixel(x, y), actual = image.pixel(x, y);
                        coverage += expected != image.pixel(0, 0) || actual != image.pixel(0, 0);
                        differences += expected != actual;
                    }
                std::printf("%s scale %.6f: %zu / %zu differing pixels\n", name, double(scale), differences, coverage);
                require(coverage > 0, "Static line raster comparison must include visible lines");
                require(differences <= coverage / 100, "Indexed static lines must preserve raster output within 1%");
                require(item->vertexCount < edges.size() * 0.60
                            && item->bufferBytes < edges.size() * 12 * 0.60,
                        "Compact static lines must reduce vertices and buffer bytes by at least 40%");
            }
            const int builds = item->builds;
            QEventLoop loop;
            QTimer timeout;
            timeout.setSingleShot(true);
            QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
            QElapsedTimer frame, throughput;
            std::vector<double> times;
            int frames = 0;
            const auto before = QObject::connect(&window, &QQuickWindow::beforeSynchronizing, &window,
                                                  [&frame] { frame.start(); }, Qt::DirectConnection);
            const auto after = QObject::connect(&window, &QQuickWindow::afterRendering, &window, [&] {
                if (frames >= 10)
                    times.push_back(frame.nsecsElapsed() / 1e6);
            }, Qt::DirectConnection);
            const auto swapped = QObject::connect(&window, &QQuickWindow::frameSwapped, &loop, [&] {
                ++frames;
                if (frames == 10)
                    throughput.start();
                if (frames == 110)
                    loop.quit();
                else
                {
                    item->angle = 13 + frames * 0.05;
                    item->update();
                }
            }, Qt::QueuedConnection);
            item->update();
            timeout.start(10000);
            loop.exec();
            const double elapsed = throughput.isValid() ? throughput.nsecsElapsed() / 1e6 : 0;
            QObject::disconnect(before);
            QObject::disconnect(after);
            QObject::disconnect(swapped);
            require(frames == 110 && times.size() == 100, "Static line benchmark must complete all retained frames");
            require(item->builds == builds, "Camera changes must not rebuild cached static line geometry");
            std::sort(times.begin(), times.end());
            std::printf("%s %s scale %.6f: %zu vertices, %zu buffer bytes, %zu nodes; median CPU sync/submit %.3f ms; %.1f renders/s\n",
                        name, indexed ? "compact/indexed" : "original", double(scale), item->vertexCount,
                        item->bufferBytes, item->nodeCount,
                        times[50], 100000.0 / elapsed);
        }
    }
    return true;
}

class WaterMeshItem : public QQuickItem
{
public:
    explicit WaterMeshItem(const std::vector<Vertex>& triangles) : m_triangles(triangles)
    {
        setFlag(ItemHasContents);
    }

    void setEffect(bool enabled, float time)
    {
        m_enabled = enabled;
        m_time = time;
        update();
    }

    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) override
    {
        if (oldNode && m_builtEnabled != m_enabled)
        {
            delete oldNode;
            oldNode = nullptr;
        }
        if (oldNode)
        {
            if (m_enabled)
                updateWaterMaterial(oldNode, m_time, static_cast<float>(window()->effectiveDevicePixelRatio()));
            return oldNode;
        }
        std::vector<QSGGeometry::ColoredPoint2D> vertices(m_triangles.size());
        for (size_t i = 0; i < m_triangles.size(); ++i)
        {
            const Vertex& point = m_triangles[i];
            vertices[i].set(640.0f + point.x * 0.041472f, 384.0f - point.y * 0.041472f, 255, 255, 255, 255);
        }
        QSGNode* geometry = createSceneGraphGeometry(vertices, QSGGeometry::DrawTriangles, 1.0);
        if (m_enabled)
            applyWaterMaterial(geometry, m_time, static_cast<float>(window()->effectiveDevicePixelRatio()));
        m_builtEnabled = m_enabled;
        return geometry;
    }

private:
    const std::vector<Vertex>& m_triangles;
    bool m_enabled = false;
    bool m_builtEnabled = false;
    float m_time = 0;
};

class WaterEffectItem : public QQuickItem
{
public:
    WaterEffectItem()
    {
        setFlag(ItemHasContents);
    }

    void setEffect(bool enabled, float time)
    {
        m_enabled = enabled;
        m_time = time;
        update();
    }

    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) override
    {
        if (oldNode && m_builtEnabled != m_enabled)
        {
            delete oldNode;
            oldNode = nullptr;
        }
        if (!oldNode)
        {
            auto* root = new QSGNode;
            m_background = rectangle(0, 0, 200, 140, QColor::fromRgbF(0.05, 0.12, 0.25));
            QSGNode* land = rectangle(30, 20, 170, 120, QColor(0, 153, 0));
            m_inland = rectangle(80, 50, 120, 90, QColor::fromRgbF(0.05, 0.12, 0.25));
            if (m_enabled)
            {
                applyWaterMaterial(m_background, m_time, static_cast<float>(window()->effectiveDevicePixelRatio()));
                applyWaterMaterial(m_inland, m_time, static_cast<float>(window()->effectiveDevicePixelRatio()));
            }
            root->appendChildNode(m_background);
            root->appendChildNode(land);
            root->appendChildNode(m_inland);
            m_builtEnabled = m_enabled;
            oldNode = root;
        }
        if (m_enabled)
        {
            const float ratio = static_cast<float>(window()->effectiveDevicePixelRatio());
            updateWaterMaterial(m_background, m_time, ratio);
            updateWaterMaterial(m_inland, m_time, ratio);
        }
        return oldNode;
    }

private:
    static QSGNode* rectangle(float left, float top, float right, float bottom, const QColor& color)
    {
        const auto point = [&color](float x, float y) {
            QSGGeometry::ColoredPoint2D result;
            result.set(x, y, color.red(), color.green(), color.blue(), 255);
            return result;
        };
        const std::vector<QSGGeometry::ColoredPoint2D> vertices = {
            point(left, top), point(right, top), point(right, bottom),
            point(left, top), point(right, bottom), point(left, bottom)};
        return createSceneGraphGeometry(vertices, QSGGeometry::DrawTriangles, 1.0);
    }

    bool m_enabled = false;
    bool m_builtEnabled = false;
    float m_time = 0;
    QSGNode* m_background = nullptr;
    QSGNode* m_inland = nullptr;
};

class WaterBackgroundItem : public QQuickItem
{
public:
    WaterBackgroundItem() { setFlag(ItemHasContents); }

    void setEffect(bool enabled)
    {
        m_enabled = enabled;
        update();
    }

    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) override
    {
        return SceneGraphMapRenderer::update(oldNode, {}, nullptr, size(), QMatrix4x4(), 1.0,
                                             m_enabled, window()->effectiveDevicePixelRatio());
    }

private:
    bool m_enabled = false;
};

bool testWaterEffectRendering()
{
    QOpenGLContext context;
    if (!context.create())
    {
        std::printf("OpenGL context unavailable; skipping water effect comparison\n");
        return false;
    }
    QQuickWindow window;
    window.setPosition(-30000, -30000);
    window.resize(200, 140);
    window.setColor(Qt::black);
    auto* item = new WaterEffectItem;
    item->setParentItem(window.contentItem());
    item->setSize(QSizeF(200, 140));
    window.show();
    QGuiApplication::processEvents();
    const auto capture = [&window]() {
        const QImage image = window.grabWindow();
        require(!image.isNull(), "Water effect scene should render");
        return image.scaled(200, 140).convertToFormat(QImage::Format_RGB32);
    };
    const QImage disabled = capture();
    if (window.rendererInterface()->graphicsApi() != QSGRendererInterface::OpenGL)
    {
        std::printf("OpenGL scene graph unavailable; skipping water effect comparison\n");
        return false;
    }
    item->setEffect(true, 0);
    const QImage first = capture();
    item->setEffect(true, 0.25f);
    const QImage advancing = capture();
    const auto motionError = [&first, &advancing](int dx, int dy) {
        int error = 0;
        // Track wavefronts across full-width ocean bands, with no overlapping land.
        for (int band : {6, 126})
        {
            for (int y = band; y < band + 8; ++y)
            {
                for (int x = 10; x < 190; ++x)
                {
                    const QRgb before = first.pixel(x, y);
                    const QRgb after = advancing.pixel(x + dx, y + dy);
                    error += std::abs(qGreen(before) - qGreen(after))
                             + std::abs(qBlue(before) - qBlue(after));
                }
            }
        }
        return error;
    };
    const int stationaryError = motionError(0, 0);
    int bestError = stationaryError;
    int bestDx = 0;
    int bestDy = 0;
    for (int dx = 0; dx <= 8; ++dx)
    {
        for (int dy = -4; dy <= 4; ++dy)
        {
            const int error = motionError(dx, dy);
            if (error < bestError)
            {
                bestError = error;
                bestDx = dx;
                bestDy = dy;
            }
        }
    }
    std::printf("Water wave motion: (%d, %d) pixels over 0.25 s, error %d vs stationary %d\n",
                bestDx, bestDy, bestError, stationaryError);
    require(bestDx > 0 && bestError < stationaryError * 9 / 10,
            "Water waves must propagate coherently rather than wobble in place");
    item->setEffect(true, 3);
    const QImage second = capture();
    item->setEffect(true, 0);
    require(capture() == first, "Random water must remain deterministic at a fixed simulation time");
    item->setOpacity(0.5);
    const QImage translucent = capture();
    for (int y = 0; y < first.height(); ++y)
    {
        for (int x = 0; x < first.width(); ++x)
        {
            // Compare only ocean pixels: inherited opacity blends overlapping nodes separately.
            if (x >= 30 && x < 170 && y >= 20 && y < 120)
                continue;
            const QRgb full = first.pixel(x, y);
            const QRgb half = translucent.pixel(x, y);
            require(std::abs(qRed(half) * 2 - qRed(full)) <= 2
                        && std::abs(qGreen(half) * 2 - qGreen(full)) <= 2
                        && std::abs(qBlue(half) * 2 - qBlue(full)) <= 2,
                    "Bright water caustics must blend correctly at half opacity");
        }
    }
    item->setOpacity(1.0);
    item->setEffect(false, 3);
    const QImage restored = capture();
    for (const QPoint point : {QPoint(10, 10), QPoint(100, 70)})
    {
        require(disabled.pixel(point) != first.pixel(point), "Water effect must change ocean and inland water");
        require(first.pixel(point) != second.pixel(point), "Water effect must animate");
        require(disabled.pixel(point) == restored.pixel(point), "Disabling water effect must restore water color");
    }
    require(disabled.pixel(50, 40) == first.pixel(50, 40) && first.pixel(50, 40) == second.pixel(50, 40),
            "Water effect must not change land");

    item->setVisible(false);
    auto* background = new WaterBackgroundItem;
    background->setParentItem(window.contentItem());
    background->setSize(QSizeF(200, 140));
    const QImage originalBackground = capture();
    background->setEffect(true);
    const QImage animatedBackground = capture();
    int mutedHighlights = 0;
    int navyBody = 0;
    int blueDominant = 0;
    for (int y = 0; y < animatedBackground.height(); ++y)
    {
        for (int x = 0; x < animatedBackground.width(); ++x)
        {
            const QColor color = animatedBackground.pixelColor(x, y);
            mutedHighlights += color.green() > 36 && color.blue() > 80;
            navyBody += color.red() < 32 && color.green() < 60
                        && color.blue() > 25 && color.blue() < 110
                        && color.blue() > color.green() + 15;
            blueDominant += color.blue() > color.green() && color.green() > color.red();
        }
    }
    const int pixels = animatedBackground.width() * animatedBackground.height();
    require(mutedHighlights > pixels / 100 && mutedHighlights < pixels / 3,
            "Navy water must retain sparse, muted highlights rather than a uniform glow");
    require(navyBody > pixels * 7 / 10 && blueDominant > pixels * 9 / 10,
            "Water must remain predominantly dark navy rather than turquoise");
    background->setEffect(false);
    const QImage restoredBackground = capture();
    require(originalBackground.pixel(100, 70) != animatedBackground.pixel(100, 70),
            "The renderer must apply the effect to the ocean background");
    require(originalBackground.pixel(100, 70) == restoredBackground.pixel(100, 70),
            "The renderer must restore the ocean background when the effect is disabled");
    return true;
}

void testCoastlineRasterParity()
{
    ShapefileLayerParser parser(QStringLiteral("hmiios2014/sgMap/singapore"));
    const LayerGeometry geometry = parser.parseBase();
    require(!geometry.vertices.empty(), "Coastline shapefile should load for raster parity testing");

    double minX = geometry.vertices.front().x;
    double maxX = minX;
    double minY = geometry.vertices.front().y;
    double maxY = minY;
    for (const Vertex& point : geometry.vertices)
    {
        minX = std::min(minX, static_cast<double>(point.x));
        maxX = std::max(maxX, static_cast<double>(point.x));
        minY = std::min(minY, static_cast<double>(point.y));
        maxY = std::max(maxY, static_cast<double>(point.y));
    }

    constexpr int imageWidth = 1024;
    constexpr int imageHeight = 768;
    constexpr double padding = 8.0;
    const double scale = std::min((imageWidth - 2.0 * padding) / (maxX - minX),
                                  (imageHeight - 2.0 * padding) / (maxY - minY));
    const double drawnWidth = (maxX - minX) * scale;
    const double drawnHeight = (maxY - minY) * scale;
    const double offsetX = (imageWidth - drawnWidth) / 2.0;
    const double offsetY = (imageHeight - drawnHeight) / 2.0;
    const auto toImage = [=](const Vertex& point) {
        return QPointF(offsetX + (point.x - minX) * scale, offsetY + (maxY - point.y) * scale);
    };

    QImage sourceImage(imageWidth, imageHeight, QImage::Format_ARGB32_Premultiplied);
    QImage tessellatedImage(imageWidth, imageHeight, QImage::Format_ARGB32_Premultiplied);
    QImage stencilImage(imageWidth, imageHeight, QImage::Format_Grayscale8);
    sourceImage.fill(Qt::black);
    tessellatedImage.fill(Qt::black);
    stencilImage.fill(0);
    QPainter tessellatedPainter(&tessellatedImage);
    tessellatedPainter.setRenderHint(QPainter::Antialiasing, false);
    tessellatedPainter.setPen(Qt::NoPen);
    tessellatedPainter.setBrush(Qt::white);

    const int ringCount = std::min(static_cast<int>(geometry.renderType.size()),
                                   static_cast<int>(geometry.rings.size()) - 1);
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

        std::vector<Vertex> fanVertices;
        std::vector<PolygonRingRange> fanTriangles;
        QPainterPath legacyFillPath;
        legacyFillPath.setFillRule(Qt::OddEvenFill);
        appendFanTriangles(geometry.vertices, start, end, fanVertices, fanTriangles);
        QImage ringParityMask(imageWidth, imageHeight, QImage::Format_Grayscale8);
        QImage ringUnionMask(imageWidth, imageHeight, QImage::Format_Grayscale8);
        ringParityMask.fill(0);
        ringUnionMask.fill(0);
        QPainter parityPainter(&ringParityMask);
        QPainter unionPainter(&ringUnionMask);
        parityPainter.setRenderHint(QPainter::Antialiasing, false);
        unionPainter.setRenderHint(QPainter::Antialiasing, false);
        parityPainter.setPen(Qt::NoPen);
        unionPainter.setPen(Qt::NoPen);
        parityPainter.setBrush(Qt::white);
        unionPainter.setBrush(Qt::white);
        double minImageX = imageWidth;
        double maxImageX = 0;
        double minImageY = imageHeight;
        double maxImageY = 0;
        for (size_t triangle = 0; triangle < fanTriangles.size(); ++triangle)
        {
            const PolygonRingRange range = fanTriangles[triangle];
            const QPointF first = toImage(fanVertices[range.start]);
            const QPointF second = toImage(fanVertices[range.start + 1]);
            const QPointF third = toImage(fanVertices[range.start + 2]);
            legacyFillPath.moveTo(first);
            legacyFillPath.lineTo(second);
            legacyFillPath.lineTo(third);
            legacyFillPath.closeSubpath();

            QPolygonF fanTriangle;
            fanTriangle << first << second << third;
            unionPainter.drawPolygon(fanTriangle);
            for (const QPointF& point : fanTriangle)
            {
                minImageX = std::min(minImageX, point.x());
                maxImageX = std::max(maxImageX, point.x());
                minImageY = std::min(minImageY, point.y());
                maxImageY = std::max(maxImageY, point.y());
            }
        }
        parityPainter.drawPath(legacyFillPath);
        parityPainter.end();
        unionPainter.end();

        const int left = qBound(0, static_cast<int>(std::floor(minImageX)), imageWidth - 1);
        const int right = qBound(0, static_cast<int>(std::ceil(maxImageX)), imageWidth - 1);
        const int top = qBound(0, static_cast<int>(std::floor(minImageY)), imageHeight - 1);
        const int bottom = qBound(0, static_cast<int>(std::ceil(maxImageY)), imageHeight - 1);
        for (int y = top; y <= bottom; ++y)
        {
            auto* stencilLine = stencilImage.scanLine(y);
            const auto* parityLine = ringParityMask.constScanLine(y);
            const auto* unionLine = ringUnionMask.constScanLine(y);
            auto* sourceLine = reinterpret_cast<QRgb*>(sourceImage.scanLine(y));
            for (int x = left; x <= right; ++x)
            {
                if (parityLine[x] != 0)
                {
                    stencilLine[x] = stencilLine[x] == 0 ? 255 : 0;
                }
                if (unionLine[x] != 0 && stencilLine[x] != 0)
                {
                    sourceLine[x] = qRgb(255, 255, 255);
                }
            }
        }

        const std::vector<Vertex> triangles = triangulatePolygonRings(geometry.vertices, {{start, end}});
        for (size_t i = 0; i + 2 < triangles.size(); i += 3)
        {
            QPolygonF triangle;
            triangle << toImage(triangles[i]) << toImage(triangles[i + 1]) << toImage(triangles[i + 2]);
            tessellatedPainter.drawPolygon(triangle);
        }
    }
    tessellatedPainter.end();

    size_t sourcePixels = 0;
    size_t unionPixels = 0;
    size_t differingPixels = 0;
    for (int y = 0; y < imageHeight; ++y)
    {
        const auto* sourceLine = reinterpret_cast<const QRgb*>(sourceImage.constScanLine(y));
        const auto* tessellatedLine = reinterpret_cast<const QRgb*>(tessellatedImage.constScanLine(y));
        for (int x = 0; x < imageWidth; ++x)
        {
            const bool sourceFilled = qRed(sourceLine[x]) != 0;
            const bool tessellatedFilled = qRed(tessellatedLine[x]) != 0;
            sourcePixels += sourceFilled;
            unionPixels += sourceFilled || tessellatedFilled;
            differingPixels += sourceFilled != tessellatedFilled;
        }
    }
    require(sourcePixels > 0, "Coastline raster should contain filled land pixels");
    require(differingPixels <= unionPixels / 100,
            "Scene-graph coastline tessellation must match source polygon fill within one percent");
}

void testLargeLayers()
{
    ShapefileLayerParser coastParser(QStringLiteral("hmiios2014/sgMap/singapore"));
    LayerParser::Options options;
    options.baseProperty = coastParser.parseBase().property;
    struct LayerCase
    {
        const char* name;
        bool subtract;
        bool manMade;
    };
    for (const LayerCase& layer : {LayerCase{"singapore.osm-buildings", false, false},
                                   {"singapore.osm-waterareas", true, false},
                                   {"singapore.osm-landusages", false, false},
                                   {"singapore.osm-polygon", false, true}})
    {
        ShapefileLayerParser parser(QStringLiteral("hmiios2014/sgMap/") + QString::fromLatin1(layer.name),
                                   layer.manMade ? QStringLiteral("man_made") : QString());
        options.useWgs84BuildTransform = layer.manMade;
        const LayerGeometry geometry = parser.parse(options);
        require(!geometry.vertices.empty(), "Large map layer should load");
        const auto start = std::chrono::steady_clock::now();
        std::vector<PolygonRingRange> rings;
        size_t outputVertices = 0;
        for (size_t i = 0; i + 1 < geometry.rings.size() && i < geometry.renderType.size(); ++i)
        {
            if (geometry.renderType[i] != SHPT_POLYGON || geometry.rings[i + 1] - geometry.rings[i] < 3)
                continue;
            const PolygonRingRange ring{geometry.rings[i], geometry.rings[i + 1]};
            if (layer.subtract)
                rings.push_back(ring);
            else
                outputVertices += triangulatePolygonRings(geometry.vertices, {ring}).size();
        }
        if (layer.subtract)
            outputVertices = triangulatePolygonRings(geometry.vertices, rings).size();
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start);
        std::printf("%s: %zu source vertices, %zu triangle vertices, %lld ms\n",
                    layer.name, geometry.vertices.size(), outputVertices, static_cast<long long>(elapsed.count()));
        require(outputVertices > 0, "Large map layer should produce triangles");
        require(outputVertices < geometry.vertices.size() * 30,
                "Large map tessellation must not explode in size");
    }
}

bool testWaterRasterParity(bool renderScene)
{
    ShapefileLayerParser coastParser(QStringLiteral("hmiios2014/sgMap/singapore"));
    LayerParser::Options options;
    options.baseProperty = coastParser.parseBase().property;
    ShapefileLayerParser waterParser(QStringLiteral("hmiios2014/sgMap/singapore.osm-waterareas"));
    const LayerGeometry water = waterParser.parse(options);
    constexpr int width = 1280;
    constexpr int height = 768;
    constexpr double scale = 0.041472;
    const auto toImage = [](const Vertex& point) {
        return QPointF(width / 2.0 + point.x * scale, height / 2.0 - point.y * scale);
    };

    QPainterPath source;
    source.setFillRule(Qt::OddEvenFill);
    std::vector<PolygonRingRange> rings;
    for (size_t i = 0; i + 1 < water.rings.size() && i < water.renderType.size(); ++i)
    {
        const int start = water.rings[i];
        const int end = water.rings[i + 1];
        if (water.renderType[i] != SHPT_POLYGON || end - start < 3)
            continue;
        rings.push_back({start, end});
        source.moveTo(toImage(water.vertices[start]));
        for (int j = start + 1; j < end; ++j)
            source.lineTo(toImage(water.vertices[j]));
        source.closeSubpath();
    }

    QImage reference(width, height, QImage::Format_ARGB32_Premultiplied);
    QImage actual(width, height, QImage::Format_ARGB32_Premultiplied);
    reference.fill(Qt::black);
    actual.fill(Qt::black);
    QPainter painter(&reference);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    painter.drawPath(source);
    painter.end();
    painter.begin(&actual);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    const auto triangles = triangulatePolygonRings(water.vertices, rings);
    for (size_t i = 0; i + 2 < triangles.size(); i += 3)
    {
        QPolygonF triangle;
        triangle << toImage(triangles[i]) << toImage(triangles[i + 1]) << toImage(triangles[i + 2]);
        painter.drawPolygon(triangle);
    }
    painter.end();

    QImage sceneImage;
    QImage effectImage;
    QImage animatedImage;
    QImage restoredImage;
    if (renderScene)
    {
        QOpenGLContext context;
        if (!context.create())
        {
            std::printf("OpenGL context unavailable; skipping render comparison\n");
            return false;
        }
        QQuickWindow window;
        window.setColor(Qt::black);
        window.resize(width, height);
        window.setPosition(-30000, -30000);
        auto* item = new WaterMeshItem(triangles);
        item->setParentItem(window.contentItem());
        item->setSize(QSizeF(width, height));
        window.show();
        QGuiApplication::processEvents();
        const QImage captured = window.grabWindow();
        if (window.rendererInterface()->graphicsApi() != QSGRendererInterface::OpenGL)
        {
            std::printf("OpenGL scene graph unavailable; skipping render comparison\n");
            return false;
        }
        require(!captured.isNull(), "Scene graph should render a water mesh image");
        sceneImage = captured.scaled(width, height).convertToFormat(QImage::Format_ARGB32_Premultiplied);
        item->setEffect(true, 0);
        effectImage = window.grabWindow().scaled(width, height).convertToFormat(QImage::Format_ARGB32_Premultiplied);
        item->setEffect(true, 3);
        animatedImage = window.grabWindow().scaled(width, height).convertToFormat(QImage::Format_ARGB32_Premultiplied);
        item->setEffect(false, 3);
        restoredImage = window.grabWindow().scaled(width, height).convertToFormat(QImage::Format_ARGB32_Premultiplied);
        require(!effectImage.isNull() && !animatedImage.isNull() && !restoredImage.isNull(),
                "Scene graph should render water effect frames");
    }

    size_t unionPixels = 0;
    size_t difference = 0;
    size_t sceneFarDifference = 0;
    size_t effectCoverageDifference = 0;
    size_t animatedPixels = 0;
    size_t restoredDifference = 0;
    for (int y = 0; y < height; ++y)
    {
        const auto* expected = reinterpret_cast<const QRgb*>(reference.constScanLine(y));
        const auto* got = reinterpret_cast<const QRgb*>(actual.constScanLine(y));
        const auto* scene = renderScene ? reinterpret_cast<const QRgb*>(sceneImage.constScanLine(y)) : nullptr;
        const auto* effect = renderScene ? reinterpret_cast<const QRgb*>(effectImage.constScanLine(y)) : nullptr;
        const auto* animated = renderScene ? reinterpret_cast<const QRgb*>(animatedImage.constScanLine(y)) : nullptr;
        const auto* restored = renderScene ? reinterpret_cast<const QRgb*>(restoredImage.constScanLine(y)) : nullptr;
        for (int x = 0; x < width; ++x)
        {
            const bool expectedFilled = qRed(expected[x]) != 0;
            const bool actualFilled = qRed(got[x]) != 0;
            unionPixels += expectedFilled || actualFilled;
            difference += expectedFilled != actualFilled;
            if (scene)
            {
                const bool sceneFilled = qRed(scene[x]) != 0;
                effectCoverageDifference += sceneFilled != (qRed(effect[x]) != 0);
                animatedPixels += sceneFilled && effect[x] != animated[x];
                restoredDifference += scene[x] != restored[x];
            }
            if (scene && expectedFilled != (qRed(scene[x]) != 0))
            {
                bool nearMatch = false;
                for (int dy = -2; dy <= 2 && !nearMatch; ++dy)
                    for (int dx = -2; dx <= 2 && !nearMatch; ++dx)
                    {
                        const int nx = x + dx;
                        const int ny = y + dy;
                        if (nx >= 0 && nx < width && ny >= 0 && ny < height &&
                            (qRed(reference.pixel(nx, ny)) != 0) == (qRed(scene[x]) != 0))
                            nearMatch = true;
                    }
                sceneFarDifference += !nearMatch;
            }
        }
    }
    std::printf("Water mask: %zu / %zu pixels differ\n", difference, unionPixels);
    require(unionPixels > 0 && difference <= unionPixels / 100,
            "Water tessellation must match odd-even contour coverage");
    if (renderScene)
    {
        std::printf("Scene water mask: %zu distant differences\n", sceneFarDifference);
        std::printf("Water effect: %zu coverage differences, %zu animated pixels, %zu restore differences\n",
                    effectCoverageDifference, animatedPixels, restoredDifference);
        require(sceneFarDifference <= unionPixels / 100,
                "Scene graph water mesh must match odd-even contour coverage");
        require(effectCoverageDifference == 0, "Water effect must stay inside the inland water mesh");
        require(animatedPixels > unionPixels / 10, "Inland water effect must animate");
        require(restoredDifference == 0, "Disabling the effect must restore the inland water mesh");
    }
    return true;
}
#endif
}

int main(int argc, char** argv)
{
#ifdef POLYGON_TESSELLATION_MAP_TEST
    QGuiApplication app(argc, argv);
    if (app.arguments().contains(QStringLiteral("--scene-graph")))
        return testWaterRasterParity(true) ? 0 : 77;
    if (app.arguments().contains(QStringLiteral("--water-effect")))
        return testWaterEffectRendering() ? 0 : 77;
    if (app.arguments().contains(QStringLiteral("--buildings")))
        return testStaticLineRendering(false) ? 0 : 77;
    if (app.arguments().contains(QStringLiteral("--minor-roads")))
        return testStaticLineRendering(true) ? 0 : 77;
#else
    (void)argc;
    (void)argv;
#endif
    testSceneGraphGeometryChunks();
    testIndexedLines();
    const std::vector<Vertex> concave = {
        vertex(0, 0), vertex(4, 0), vertex(4, 1), vertex(1, 1), vertex(1, 4), vertex(0, 4), vertex(0, 0)};
    const auto concaveTriangles = triangulatePolygonRings(concave, {{0, static_cast<int>(concave.size())}});
    require(std::abs(totalArea(concaveTriangles) - 7.0) < 1e-5, "Concave polygon area must be preserved");

    const std::vector<Vertex> polygonWithHole = {
        vertex(0, 0), vertex(4, 0), vertex(4, 4), vertex(0, 4), vertex(0, 0),
        vertex(1, 1), vertex(1, 3), vertex(3, 3), vertex(3, 1), vertex(1, 1)};
    const auto holedTriangles = triangulatePolygonRings(polygonWithHole, {{0, 5}, {5, 10}});
    require(std::abs(totalArea(holedTriangles) - 12.0) < 1e-5, "Polygon holes must remain unfilled");

    const std::vector<Vertex> openTriangle = {vertex(0, 0), vertex(2, 0), vertex(0, 2)};
    const auto openTriangles = triangulatePolygonRings(openTriangle, {{0, 3}});
    require(std::abs(totalArea(openTriangles) - 2.0) < 1e-5, "Open rings must be closed during tessellation");

    const std::vector<Vertex> crossing = {
        vertex(0, 0), vertex(4, 4), vertex(0, 4), vertex(4, 0)};
    const auto crossingTriangles = triangulatePolygonRings(crossing, {{0, 4}});
    require(std::abs(totalArea(crossingTriangles) - 8.0) < 1e-5,
            "Self-intersections must use odd-even coverage");

#ifdef POLYGON_TESSELLATION_MAP_TEST
    testCoastlineRasterParity();
    testWaterRasterParity(false);
    testLargeLayers();
#endif
    return 0;
}
