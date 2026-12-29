#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QOpenGLContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSGFlatColorMaterial>
#include <QSGGeometryNode>
#include <QSGRendererInterface>
#include <QSGSimpleRectNode>
#include <QSGTextNode>
#include <QSaveFile>
#include <QScreen>
#include <QTextLayout>
#include <QTimer>
#include <QtMath>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <utility>
#include <vector>

#include "BusInfoService.h"
#include "FlightTrackingService.h"
#include "MapLayer.h"
#include "MapViewModel.h"
#include "SceneGraphMapRenderer.h"
#include "TSDMapItem.h"
#include "TSDWindow.h"
#include "flightLayerParser.h"

namespace
{
class TestLayer : public MapLayer
{
public:
    TestLayer(std::uint64_t id, const std::uint64_t& mask, TSDWindow& backend, LayerGeometry geometry,
              std::uint64_t textId = 0, FillMode fillMode = FillMode::None)
        : MapLayer(id, textId, nullptr, mask, backend, fillMode)
    {
        publishGeometry(std::move(geometry));
    }
    void setGeometry(LayerGeometry geometry) { publishGeometry(std::move(geometry)); }
};

class TestLiveLayer : public LiveMapLayer
{
public:
    TestLiveLayer(std::uint64_t id, std::uint64_t textId, const std::uint64_t& mask, TSDWindow& backend,
                  LayerGeometry geometry, LabelStyle style)
        : LiveMapLayer(id, textId, nullptr, mask, backend, style)
    {
        publishGeometry(std::move(geometry));
    }
};

class TrailItem : public QQuickItem
{
public:
    explicit TrailItem(const QVector<MapLayer*>& layers) : m_layers(layers) { setFlag(ItemHasContents); }

    void setView(qreal scale, qreal rotation = 0)
    {
        m_scale = scale;
        m_rotation = rotation;
        update();
    }

    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) override
    {
        QMatrix4x4 matrix;
        matrix.translate(m_rotation == 0 ? 0 : 80, m_rotation == 0 ? 20 : 0);
        matrix.scale(m_scale);
        matrix.rotate(m_rotation, 0, 0, 1);
        return SceneGraphMapRenderer::update(oldNode, m_layers, nullptr, size(), matrix, m_scale, false,
                                             window()->effectiveDevicePixelRatio());
    }

private:
    QVector<MapLayer*> m_layers;
    qreal m_scale = 1;
    qreal m_rotation = 0;
};

bool check(bool condition, const char* message)
{
    if (!condition)
        std::fprintf(stderr, "%s\n", message);
    return condition;
}

bool matchesSourceOver(const QColor& pixel, const QColor& color, const QColor& background)
{
    const qreal alpha = color.alpha() / 255.0;
    const auto blend = [alpha](int source, int destination) {
        return qRound(qRound(source * alpha) + destination * (1 - alpha));
    };
    return qAbs(pixel.red() - blend(color.red(), background.red())) <= 2
           && qAbs(pixel.green() - blend(color.green(), background.green())) <= 2
           && qAbs(pixel.blue() - blend(color.blue(), background.blue())) <= 2;
}

bool testHiddenCategories(TSDWindow& backend)
{
    const std::uint64_t mask = TSDWindow::LAND_USAGE;
    LayerGeometry geometry;
    geometry.vertices = {{20, 20, 0}, {50, 50, 0}, {80, 20, 0}, {90, 20, 0}, {120, 50, 0}, {150, 20, 0}};
    geometry.rings = {0, 3, 6};
    geometry.renderType = {SHPT_POLYGON, SHPT_POLYGON};
    geometry.categories = {"forest", "park"};
    geometry.ringCategory = {0, 1};
    TestLayer landUse(TSDWindow::LAND_USAGE, mask, backend, geometry, 0, MapLayer::FillMode::Fill);

    std::unique_ptr<QSGNode> root;
    const auto filledVertices = [&] {
        root.reset(SceneGraphMapRenderer::update(root.release(), {&landUse}, nullptr, QSizeF(180, 90), QMatrix4x4(), 1,
                                                 false, 1));
        int count = 0;
        const auto visit = [&count](const auto& self, QSGNode* node) -> void {
            if (node->type() == QSGNode::GeometryNodeType)
            {
                const auto* mesh = static_cast<QSGGeometryNode*>(node)->geometry();
                if (mesh->drawingMode() == QSGGeometry::DrawTriangles
                    && mesh->sizeOfVertex() == sizeof(QSGGeometry::ColoredPoint2D))
                    count += mesh->vertexCount();
            }
            for (QSGNode* child = node->firstChild(); child; child = child->nextSibling())
                self(self, child);
        };
        visit(visit, root.get());
        return count;
    };
    const int all = filledVertices();
    landUse.setHiddenCategories({QStringLiteral("forest")});
    const int filtered = filledVertices();
    landUse.setHiddenCategories({});
    return check(all == 6 && filtered == 3 && filledVertices() == 6,
                 "Hiding a category must remove only its polygons, and showing it must restore them");
}

bool testStaticLineLayers(TSDWindow& backend)
{
    const std::uint64_t mask = TSDWindow::BUILDING | TSDWindow::MINOR_ROADS;
    LayerGeometry geometry;
    geometry.vertices = {{20, 20, 0}, {50, 50, 0}, {80, 20, 0}};
    geometry.rings = {0, 3};
    geometry.renderType = {SHPT_POLYGON};
    TestLayer building(TSDWindow::BUILDING, mask, backend, geometry);
    geometry.renderType = {SHPT_ARC};
    TestLayer roads(TSDWindow::MINOR_ROADS, mask, backend, geometry);
    for (MapLayer* layer : {&building, &roads})
    {
        std::unique_ptr<QSGNode> root(
            SceneGraphMapRenderer::update(nullptr, {layer}, nullptr, QSizeF(180, 90), QMatrix4x4(), 1, false, 1));
        int indexedNodes = 0;
        bool colorsPreserved = true;
        const auto visit = [&](const auto& self, QSGNode* node) -> void {
            if (node->type() == QSGNode::GeometryNodeType)
            {
                const auto* geometryNode = static_cast<QSGGeometryNode*>(node);
                const auto* mesh = geometryNode->geometry();
                if (mesh && mesh->indexCount() == 4 && mesh->drawingMode() == QSGGeometry::DrawLines
                    && mesh->sizeOfVertex() == sizeof(QSGGeometry::Point2D))
                {
                    ++indexedNodes;
                    const QColor color = SceneGraphMapRenderer::layerColor(layer == &roads ? 14 : 10);
                    const auto* material = static_cast<QSGFlatColorMaterial*>(geometryNode->material());
                    const QColor actual = material->color();
                    colorsPreserved =
                        actual.alpha() == color.alpha()
                        && qRound(actual.redF() * actual.alpha()) == qRound(color.red() * color.alpha() / 255.0)
                        && qRound(actual.greenF() * actual.alpha()) == qRound(color.green() * color.alpha() / 255.0)
                        && qRound(actual.blueF() * actual.alpha()) == qRound(color.blue() * color.alpha() / 255.0);
                }
            }
            for (QSGNode* child = node->firstChild(); child; child = child->nextSibling())
                self(self, child);
        };
        visit(visit, root.get());
        if (!check(
                indexedNodes == 1 && colorsPreserved,
                "Actual BUILDING and MINOR_ROADS layers must use compact indexed geometry with correct palette alpha"))
            return false;
    }
    return true;
}

int testRoadAlphaRendering(TSDWindow::DisplayMaskBits layer)
{
    auto model = std::make_shared<MapViewModel>();
    BusInfoService bus;
    FlightTrackingService flight;
    TSDWindow backend(&bus, &flight, model);
    const std::uint64_t mask = layer;
    const unsigned int colorIndex = backend.myLog2(mask);
    LayerGeometry geometry;
    geometry.vertices = {{20, 20, 0}, {150, 20, 0}};
    geometry.rings = {0, 2};
    geometry.renderType = {SHPT_ARC};
    TestLayer road(mask, mask, backend, geometry);
    QQuickWindow window;
    window.setPosition(-30000, -30000);
    window.resize(180, 90);
    auto* item = new TrailItem({&road});
    item->setParentItem(window.contentItem());
    item->setSize(QSizeF(180, 90));
    window.show();
    QGuiApplication::processEvents();
    const auto capture = [&](float opacity) {
        LayerGeometry next = geometry;
        if (opacity >= 0)
            next.vertexOpacity = {opacity, opacity};
        road.setGeometry(std::move(next));
        item->update();
        return window.grabWindow().scaled(180, 90).convertToFormat(QImage::Format_RGB32);
    };
    const QImage uniform = capture(-1);
    if (window.rendererInterface()->graphicsApi() != QSGRendererInterface::OpenGL)
    {
        std::fprintf(stderr, "Skipping road alpha test: no OpenGL scene graph\n");
        return 77;
    }
    const QImage zero = capture(0);
    const QImage low = capture(0.25);
    const QImage full = capture(1);
    if (!check(!uniform.isNull() && !zero.isNull() && !low.isNull() && !full.isNull(),
               "Road alpha test must render all opacity levels"))
        return 1;
    const QColor background = zero.pixelColor(10, 10);
    const QColor zeroPixel = zero.pixelColor(80, 40);
    const QColor lowPixel = low.pixelColor(80, 40);
    const QColor fullPixel = full.pixelColor(80, 40);
    const QColor uniformPixel = uniform.pixelColor(80, 40);
    const QColor color = SceneGraphMapRenderer::layerColor(colorIndex);
    std::printf("Road palette %u alpha: zero=(%d,%d,%d), low=(%d,%d,%d), full=(%d,%d,%d)\n", colorIndex,
                zeroPixel.red(), zeroPixel.green(), zeroPixel.blue(), lowPixel.red(), lowPixel.green(), lowPixel.blue(),
                fullPixel.red(), fullPixel.green(), fullPixel.blue());
    return check(zeroPixel == background, "Zero road alpha must leave the background unchanged")
                   && check(
                       color.alpha() == 0 || (fullPixel.red() > lowPixel.red() && lowPixel.red() >= background.red()),
                       "Increasing road alpha must increase road intensity")
                   && check(matchesSourceOver(fullPixel, color, background),
                            "Road pixels must use source-over blending with the palette alpha")
                   && check(qAbs(uniformPixel.red() - fullPixel.red()) <= 2
                                && qAbs(uniformPixel.green() - fullPixel.green()) <= 2
                                && qAbs(uniformPixel.blue() - fullPixel.blue()) <= 2,
                            "Uniform and per-vertex-opacity road paths must agree")
               ? 0
               : 1;
}

class ColorAlphaItem : public QQuickItem
{
public:
    QColor overlayColor{220, 100, 240, 0};
    explicit ColorAlphaItem(const QVector<MapLayer*>& layers) : m_layers(layers) { setFlag(ItemHasContents); }

    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) override
    {
        QSGNode* root = SceneGraphMapRenderer::update(oldNode, m_layers, nullptr, size(), QMatrix4x4(), 1, false,
                                                      window()->effectiveDevicePixelRatio());
        QSGNode* overlay = SceneGraphMapRenderer::overlayNode(root);
        SceneGraphMapRenderer::beginOverlay(overlay);
        SceneGraphMapRenderer::addPolyline(overlay, {QPointF(10, 20), QPointF(60, 20)}, overlayColor, 1);
        SceneGraphMapRenderer::addPolygon(overlay, {QPointF(80, 10), QPointF(140, 10), QPointF(110, 40)}, overlayColor);
        SceneGraphMapRenderer::addPoints(overlay, {QPointF(180, 20)}, overlayColor, 12);
        SceneGraphMapRenderer::addRect(overlay, QRectF(220, 10, 40, 30), overlayColor);
        SceneGraphMapRenderer::endOverlay(overlay);
        return root;
    }

private:
    QVector<MapLayer*> m_layers;
};

int testColorAlphaRendering()
{
    auto model = std::make_shared<MapViewModel>();
    BusInfoService bus;
    FlightTrackingService flight;
    TSDWindow backend(&bus, &flight, model);
    const std::uint64_t mask = TSDWindow::LAND_USAGE | TSDWindow::PLACES | TSDWindow::BUILDING;
    LayerGeometry fill;
    fill.vertices = {{10, 110, 0}, {60, 110, 0}, {60, 160, 0}, {10, 160, 0}};
    fill.rings = {0, 4};
    fill.renderType = {SHPT_POLYGON};
    TestLayer land(TSDWindow::LAND_USAGE, mask, backend, fill, 0, MapLayer::FillMode::Fill);
    LayerGeometry points;
    points.vertices = {{110, 135, 0}};
    points.rings = {0, 1};
    points.renderType = {SHPT_POINT};
    TestLayer places(TSDWindow::PLACES, mask, backend, points);
    LayerGeometry outline;
    outline.vertices = {{180, 110, 0}, {240, 110, 0}, {240, 160, 0}, {180, 160, 0}, {180, 110, 0}};
    outline.rings = {0, 5};
    outline.renderType = {SHPT_POLYGON};
    TestLayer building(TSDWindow::BUILDING, mask, backend, outline);

    QQuickWindow window;
    window.setPosition(-30000, -30000);
    window.resize(300, 180);
    auto* item = new ColorAlphaItem({&land, &places, &building});
    item->setParentItem(window.contentItem());
    item->setSize(window.size());
    window.show();
    QGuiApplication::processEvents();
    for (int alpha : {0, 96, 255})
    {
        item->overlayColor.setAlpha(alpha);
        item->update();
        const QImage image = window.grabWindow().scaled(window.size()).convertToFormat(QImage::Format_RGB32);
        if (window.rendererInterface()->graphicsApi() != QSGRendererInterface::OpenGL)
        {
            std::fprintf(stderr, "Skipping color alpha test: no OpenGL scene graph\n");
            return 77;
        }
        if (!check(!image.isNull(), "Color alpha scene must render"))
            return 1;
        const QColor background = image.pixelColor(0, 0);
        for (const QPoint& sample : {QPoint(35, 20), QPoint(110, 20), QPoint(180, 20), QPoint(240, 20)})
            if (!check(matchesSourceOver(image.pixelColor(sample), item->overlayColor, background),
                       "Overlay lines, polygons, points and rectangles must agree at zero, partial and full alpha"))
                return 1;
        if (!check(matchesSourceOver(image.pixelColor(35, 135), SceneGraphMapRenderer::layerColor(6), background),
                   "Polygon fills must respect their palette alpha")
            || !check(matchesSourceOver(image.pixelColor(110, 135), SceneGraphMapRenderer::layerColor(2), background),
                      "Map points must respect their palette alpha")
            || !check(matchesSourceOver(image.pixelColor(210, 110), SceneGraphMapRenderer::layerColor(10), background),
                      "Indexed building outlines must respect their palette alpha"))
            return 1;
    }
    return 0;
}

class ProfiledMapItem : public TSDMapItem
{
public:
    bool measuring = false;
    std::vector<double> updateTimes;
    size_t vertices = 0;

    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) override
    {
        QElapsedTimer timer;
        timer.start();
        QSGNode* root = TSDMapItem::updatePaintNode(oldNode, data);
        if (measuring)
            updateTimes.push_back(timer.nsecsElapsed() / 1e6);
        if (!vertices && root)
        {
            const auto count = [&](const auto& self, QSGNode* node) -> size_t {
                size_t result = 0;
                if (node->type() == QSGNode::GeometryNodeType)
                {
                    const auto* geometry = static_cast<QSGGeometryNode*>(node)->geometry();
                    if (geometry)
                        result += geometry->vertexCount();
                }
                for (QSGNode* child = node->firstChild(); child; child = child->nextSibling())
                    result += self(self, child);
                return result;
            };
            const size_t loaded = count(count, root);
            if (loaded > 500000)
                vertices = loaded;
        }
        return root;
    }
};

int testFullMap(bool vsync, const QString& outputDirectory)
{
    if (!outputDirectory.isEmpty() && !QDir().mkpath(outputDirectory))
    {
        qCritical() << "Cannot create baseline output directory" << outputDirectory;
        return 1;
    }
    auto model = std::make_shared<MapViewModel>();
    model->setDisplayMask((1ULL << 25) - 1);
    model->setAutoSwing(true);
    BusInfoService bus;
    FlightTrackingService flight;
    TSDWindow backend(&bus, &flight, model);
    backend.setVsyncEnabled(vsync);
    backend.setScaleFactor(2.0736f);
    QQuickWindow window;
    QSurfaceFormat format = window.format();
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setVersion(3, 3);
    format.setSamples(4);
    format.setDepthBufferSize(24);
    format.setStencilBufferSize(8);
    format.setSwapInterval(vsync ? 1 : 0);
    window.setFormat(format);
    window.setPosition(100, 100);
    window.resize(1280, 768);
    auto* item = new ProfiledMapItem;
    item->setParentItem(window.contentItem());
    item->setSize(QSizeF(1280, 768));
    item->setRenderer(&backend);
    QObject::connect(&window, &QQuickWindow::frameSwapped, &backend, &OpenglWindow::presentationSwapped,
                     Qt::QueuedConnection);
    backend.setAnimating(true);
    window.show();
    const auto wait = [](int milliseconds) {
        QEventLoop loop;
        QTimer::singleShot(milliseconds, &loop, &QEventLoop::quit);
        loop.exec();
    };
    wait(3000);
    if (!window.isExposed() || window.rendererInterface()->graphicsApi() != QSGRendererInterface::OpenGL)
    {
        std::fprintf(stderr, "Skipping full map benchmark: no exposed OpenGL window\n");
        return 77;
    }
    if (!check(item->vertices > 500000, "Full map benchmark must load the real static layers"))
        return 1;
    QJsonArray measurements;
    const auto percentile = [](const std::vector<double>& sorted, double fraction) {
        return sorted[static_cast<size_t>(qCeil(sorted.size() * fraction)) - 1];
    };
    for (int mode = 0; mode < 3; ++mode)
    {
        backend.setScaleFactor(mode == 1 ? 32.0f : 2.0736f);
        model->setShaderToys(mode == 2);
        wait(500);
        item->updateTimes.clear();
        item->measuring = true;
        int frames = 0;
        double previousSwap = 0;
        std::vector<double> frameIntervals;
        QElapsedTimer elapsed;
        elapsed.start();
        const auto connection = QObject::connect(
            &window, &QQuickWindow::frameSwapped, &window,
            [&] {
                const double now = elapsed.nsecsElapsed() / 1e6;
                if (frames > 0)
                    frameIntervals.push_back(now - previousSwap);
                previousSwap = now;
                ++frames;
            },
            Qt::DirectConnection);
        wait(2000);
        const double milliseconds = elapsed.nsecsElapsed() / 1e6;
        QObject::disconnect(connection);
        item->measuring = false;
        if (!check(!item->updateTimes.empty() && !frameIntervals.empty(), "Full map benchmark must render frames"))
            return 1;
        std::sort(item->updateTimes.begin(), item->updateTimes.end());
        std::sort(frameIntervals.begin(), frameIntervals.end());
        std::printf(
            "Full map %s: %.1f renders/s, updatePaintNode p50/p95/p99 %.3f/%.3f/%.3f ms, frameSwapped interval "
            "p50/p95/p99 %.3f/%.3f/%.3f ms, %zu loaded vertices, idle=%s, vsync=%d, monitor=%.1f Hz\n",
            mode == 0   ? "wide"
            : mode == 1 ? "zoomed/labels"
                        : "water effect",
            frames * 1000 / milliseconds, percentile(item->updateTimes, 0.5), percentile(item->updateTimes, 0.95),
            percentile(item->updateTimes, 0.99), percentile(frameIntervals, 0.5), percentile(frameIntervals, 0.95),
            percentile(frameIntervals, 0.99), item->vertices,
            qEnvironmentVariable("QT_QPA_UPDATE_IDLE_TIME", "default").toUtf8().constData(), vsync,
            window.screen()->refreshRate());
        if (!outputDirectory.isEmpty())
        {
            const QString modeName = mode == 0   ? QStringLiteral("wide")
                                     : mode == 1 ? QStringLiteral("zoomed-labels")
                                                 : QStringLiteral("water");
            const QString imageName =
                modeName + (vsync ? QStringLiteral("-vsync.png") : QStringLiteral("-uncapped.png"));
            const QImage image = window.grabWindow();
            if (image.isNull() || !image.save(QDir(outputDirectory).filePath(imageName)))
            {
                qCritical() << "Cannot capture baseline image" << imageName;
                return 1;
            }
            QJsonArray updates;
            QJsonArray intervals;
            for (double value : item->updateTimes)
                updates.append(value);
            for (double value : frameIntervals)
                intervals.append(value);
            measurements.append(QJsonObject{
                {QStringLiteral("mode"), modeName},
                {QStringLiteral("scaleFactor"), mode == 1 ? 32.0 : 2.0736},
                {QStringLiteral("rendersPerSecond"), frames * 1000 / milliseconds},
                {QStringLiteral("measurementMs"), milliseconds},
                {QStringLiteral("frames"), frames},
                {QStringLiteral("updatePaintNodeMs"), updates},
                {QStringLiteral("frameSwappedIntervalsMs"), intervals},
                {QStringLiteral("updateP50Ms"), percentile(item->updateTimes, 0.5)},
                {QStringLiteral("updateP95Ms"), percentile(item->updateTimes, 0.95)},
                {QStringLiteral("updateP99Ms"), percentile(item->updateTimes, 0.99)},
                {QStringLiteral("frameP50Ms"), percentile(frameIntervals, 0.5)},
                {QStringLiteral("frameP95Ms"), percentile(frameIntervals, 0.95)},
                {QStringLiteral("frameP99Ms"), percentile(frameIntervals, 0.99)},
                {QStringLiteral("image"), imageName},
            });
        }
    }
    backend.setAnimating(false);
    item->setRenderer(nullptr);
    if (!outputDirectory.isEmpty())
    {
        const QJsonObject baseline{
            {QStringLiteral("scope"),
             QStringLiteral("2D map pipeline; not full QML UI, live-data or physical presentation FPS")},
            {QStringLiteral("capturedAtUtc"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
            {QStringLiteral("qtVersion"), QString::fromLatin1(qVersion())},
            {QStringLiteral("revision"), QStringLiteral(PROJECT_REVISION)},
            {QStringLiteral("backend"), QStringLiteral("opengl")},
            {QStringLiteral("renderLoop"), qEnvironmentVariable("QSG_RENDER_LOOP")},
            {QStringLiteral("idleTime"), qEnvironmentVariable("QT_QPA_UPDATE_IDLE_TIME", "default")},
            {QStringLiteral("vsyncRequested"), vsync},
            {QStringLiteral("monitorHz"), window.screen()->refreshRate()},
            {QStringLiteral("screen"), window.screen()->name()},
            {QStringLiteral("width"), window.width()},
            {QStringLiteral("height"), window.height()},
            {QStringLiteral("devicePixelRatio"), window.effectiveDevicePixelRatio()},
            {QStringLiteral("requestedMsaaSamples"), format.samples()},
            {QStringLiteral("loadedVertices"), static_cast<double>(item->vertices)},
            {QStringLiteral("autoSwing"), true},
            {QStringLiteral("measurements"), measurements},
        };
        QSaveFile report(QDir(outputDirectory)
                             .filePath(vsync ? QStringLiteral("map-baseline-vsync.json")
                                             : QStringLiteral("map-baseline-uncapped.json")));
        const QByteArray data = QJsonDocument(baseline).toJson();
        if (!report.open(QIODevice::WriteOnly) || report.write(data) != data.size() || !report.commit())
        {
            qCritical() << "Cannot write baseline report" << report.fileName() << report.errorString();
            return 1;
        }
    }
    return 0;
}

bool testOverlayReuse(QQuickWindow& window)
{
    std::unique_ptr<QSGNode> root(
        SceneGraphMapRenderer::update(nullptr, {}, nullptr, QSizeF(180, 90), QMatrix4x4(), 1, false, 1));
    QSGNode* overlay = SceneGraphMapRenderer::overlayNode(root.get());
    QFont font(QStringLiteral("Tahoma"));
    font.setPixelSize(12);
    const auto draw = [&](const QPointF& baseline, qreal angle, bool second) {
        SceneGraphMapRenderer::beginOverlay(overlay);
        SceneGraphMapRenderer::addText(overlay, &window, baseline, QStringLiteral("Road label"), font, Qt::white,
                                       angle);
        if (second)
        {
            SceneGraphMapRenderer::addRect(overlay, QRectF(0, 0, 20, 20), Qt::red);
            SceneGraphMapRenderer::addText(overlay, &window, QPointF(60, 40), QStringLiteral("Second"), font,
                                           Qt::white);
        }
        SceneGraphMapRenderer::endOverlay(overlay);
    };
    draw(QPointF(20, 30), 15, true);
    QSGNode* first = overlay->firstChild();
    QSGNode* second = overlay->lastChild();
    draw(QPointF(30, 40), 25, true);
    if (!check(overlay->firstChild() == first && overlay->lastChild() == second && first->nextSibling() != second
                   && first->nextSibling()->nextSibling() == second,
               "Overlay text nodes must be reused while retaining text/shape paint order"))
        return false;
    const auto* text = static_cast<QSGTextNode*>(first);
    if (!check(text->matrix().map(QVector3D(0, 0, 0)).toPointF() == QPointF(30, 40),
               "Reused text must follow its new baseline"))
        return false;
    draw(QPointF(30, 40), 0, false);
    if (!check(overlay->firstChild() == first && overlay->lastChild() == first,
               "Unused cached labels and shapes must be removed"))
        return false;
    SceneGraphMapRenderer::clearOverlay(overlay);
    return check(!overlay->firstChild(), "Clearing an overlay must release cached text");
}

class OverlayParityItem : public QQuickItem
{
public:
    bool cached = false;
    bool reuseChecked = false;
    bool reusePassed = false;
    int pixelSize = 18;
    QString label = QStringLiteral("Road / 120");
    QColor textColor = QColor(255, 255, 255, 180);
    explicit OverlayParityItem() { setFlag(ItemHasContents); }

    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) override
    {
        QSGNode* root = SceneGraphMapRenderer::update(oldNode, {}, nullptr, size(), QMatrix4x4(), 1, false, 1);
        QSGNode* overlay = SceneGraphMapRenderer::overlayNode(root);
        if (cached)
            SceneGraphMapRenderer::beginOverlay(overlay);
        else
            SceneGraphMapRenderer::clearOverlay(overlay);
        QFont font(QStringLiteral("Tahoma"));
        font.setPixelSize(pixelSize);
        const auto add = [&](const QPointF& baseline, const QString& value, qreal angle) {
            const QColor color = textColor;
            if (cached)
                SceneGraphMapRenderer::addText(overlay, window(), baseline, value, font, color, angle);
            else
            {
                QTextLayout layout(value, font);
                layout.beginLayout();
                QTextLine line = layout.createLine();
                line.setLineWidth(100000);
                layout.endLayout();
                auto* node = window()->createTextNode();
                node->setColor(color);
                node->addTextLayout(QPointF(baseline.x(), baseline.y() - QFontMetricsF(font).ascent()), &layout);
                QMatrix4x4 matrix;
                matrix.translate(baseline.x(), baseline.y());
                matrix.rotate(angle, 0, 0, 1);
                matrix.translate(-baseline.x(), -baseline.y());
                node->setMatrix(matrix);
                overlay->appendChildNode(node);
            }
        };
        add(QPointF(20, 40), label, 25);
        if (cached)
            SceneGraphMapRenderer::addRect(overlay, QRectF(20, 20, 60, 30), QColor(200, 20, 20, 120));
        else
            overlay->appendChildNode(new QSGSimpleRectNode(QRectF(20, 20, 60, 30), QColor(200, 20, 20, 120)));
        add(QPointF(70, 65), QStringLiteral("Bus 42"), -15);
        if (cached)
        {
            SceneGraphMapRenderer::endOverlay(overlay);
            if (!reuseChecked)
            {
                reusePassed = testOverlayReuse(*window());
                reuseChecked = true;
            }
        }
        return root;
    }
};

bool testMapLabelDispatch(TSDWindow& backend)
{
    const std::uint64_t mask = TSDWindow::PLACES | TSDWindow::PLACES_TEXT | TSDWindow::MINOR_ROADS
                               | TSDWindow::MINOR_ROADS_TEXT | TSDWindow::FLIGHTS | TSDWindow::FLIGHTS_TEXT
                               | TSDWindow::BUS_TRACKS | TSDWindow::BUS_TRACKS_TEXT;
    const QPointF anchor(140.25, 120.75);
    QPointF actualAnchor;
    qreal actualAngle = -1;
    bool followsMapRotation = true;
    int mapCalls = 0;
    QVector<QPointF> baselines;
    const MapLayerRenderContext context = {
        1,
        320,
        240,
        [anchor](double, double) { return anchor; },
        [&baselines](int x, int y, const QString&) { baselines.append(QPointF(x, y)); },
        [&](const QPointF& point, const QString&, qreal angle, bool follows) {
            actualAnchor = point;
            actualAngle = angle;
            followsMapRotation = follows;
            ++mapCalls;
        },
        12,
        3};
    Label label;
    label.longitude = 103;
    label.latitude = 1;
    label.angle = 0;
    label.text = "Point label";
    LayerGeometry points;
    points.labels.push_back(label);
    TestLayer places(TSDWindow::PLACES, mask, backend, points, TSDWindow::PLACES_TEXT);
    places.drawText(context);
    if (!check(mapCalls == 1 && actualAnchor == anchor && actualAngle == 0 && !followsMapRotation,
               "Point labels must retain their precise feature anchor without following map rotation"))
        return false;

    ShapefileLayerParser parser(QStringLiteral("./sgMap/singapore.osm-minorroads"));
    LayerGeometry roads = parser.parse(LayerParser::Options());
    const auto named =
        std::find_if(roads.labels.begin(), roads.labels.end(), [](const Label& entry) { return !entry.text.empty(); });
    if (!check(named != roads.labels.end(), "Minor-road dataset must contain a named label"))
        return false;
    Label horizontal = *named;
    horizontal.angle = 0;
    roads.labels = {horizontal};
    TestLayer road(TSDWindow::MINOR_ROADS, mask, backend, std::move(roads), TSDWindow::MINOR_ROADS_TEXT);
    road.drawText(context);
    if (!check(mapCalls == 2 && actualAnchor == anchor && actualAngle == 0 && followsMapRotation,
               "A parsed road label must follow map rotation even when its segment angle is zero"))
        return false;

    points.labels.front().text = "CALL123 30000 ft";
    TestLiveLayer flight(TSDWindow::FLIGHTS, TSDWindow::FLIGHTS_TEXT, mask, backend, points,
                         LiveMapLayer::LabelStyle::Flight);
    flight.drawText(context);
    points.labels.front().text = "42/Q1: 2 min Seats";
    TestLiveLayer bus(TSDWindow::BUS_TRACKS, TSDWindow::BUS_TRACKS_TEXT, mask, backend, points,
                      LiveMapLayer::LabelStyle::Bus);
    bus.drawText(context);
    return check(
        mapCalls == 2
            && baselines == QVector<QPointF>{QPointF(150, 119), QPointF(150, 131), QPointF(150, 90), QPointF(150, 102)},
        "Flight and bus labels must retain their separate right-side baseline placement");
}

class MapLabelItem : public QQuickItem
{
public:
    QPointF anchor{160.25, 140.75};
    qreal angle = 0;
    int pixelSize = 18;
    bool expectReuse = false;
    bool reuseChecked = false;
    bool reusePassed = true;
    QSGNode* textNode = nullptr;

    MapLabelItem() { setFlag(ItemHasContents); }

    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) override
    {
        QSGNode* root = SceneGraphMapRenderer::update(oldNode, {}, nullptr, size(), QMatrix4x4(), 1, false, 1);
        QSGNode* overlay = SceneGraphMapRenderer::overlayNode(root);
        SceneGraphMapRenderer::beginOverlay(overlay);
        QFont font(QStringLiteral("Tahoma"));
        font.setPixelSize(pixelSize);
        SceneGraphMapRenderer::addText(overlay, window(), anchor, QStringLiteral("Point / road label"), font, Qt::white,
                                       angle, SceneGraphMapRenderer::TextAnchor::AboveCenter);
        if (expectReuse)
        {
            reusePassed = reusePassed && textNode == overlay->firstChild();
            reuseChecked = true;
        }
        textNode = overlay->firstChild();
        if (angle == 0)
            SceneGraphMapRenderer::addPoints(overlay, {anchor}, Qt::red, 7);
        else
        {
            const qreal radians = qDegreesToRadians(angle);
            const QPointF direction(60 * qCos(radians), 60 * qSin(radians));
            SceneGraphMapRenderer::addPolyline(overlay, {anchor - direction, anchor + direction}, Qt::red, 2);
        }
        SceneGraphMapRenderer::endOverlay(overlay);
        return root;
    }
};

int testMapLabelRendering()
{
    auto viewModel = std::make_shared<MapViewModel>();
    BusInfoService bus;
    FlightTrackingService flight;
    TSDWindow backend(&bus, &flight, viewModel);
    if (!testMapLabelDispatch(backend))
        return 1;
    QQuickWindow window;
    window.setPosition(100, 100);
    window.resize(320, 240);
    auto* item = new MapLabelItem;
    item->setParentItem(window.contentItem());
    item->setSize(window.size());
    window.show();
    QEventLoop exposure;
    QTimer::singleShot(500, &exposure, &QEventLoop::quit);
    exposure.exec();
    if (!window.isExposed() || window.rendererInterface()->graphicsApi() != QSGRendererInterface::OpenGL)
    {
        std::fprintf(stderr, "Skipping label alignment: no exposed OpenGL window\n");
        return 77;
    }
    struct Pose
    {
        qreal angle;
        qreal uprightAngle;
        QPointF anchor;
        int pixelSize;
    };
    const Pose poses[] = {{0, 0, QPointF(160.25, 140.75), 18},
                          {45, 45, QPointF(147.75, 133.25), 18},
                          {135, -45, QPointF(173.25, 145.5), 18},
                          {-135, 45, QPointF(160.25, 140.75), 18},
                          {180, 0, QPointF(160.25, 140.75), 24}};
    int previousSize = 0;
    for (const Pose& pose : poses)
    {
        item->angle = pose.angle;
        item->anchor = pose.anchor;
        item->pixelSize = pose.pixelSize;
        item->expectReuse = previousSize == pose.pixelSize;
        item->update();
        const QImage image = window.grabWindow().scaled(window.size()).convertToFormat(QImage::Format_RGB32);
        if (!check(!image.isNull(), "Label alignment scene must render"))
            return 1;
        const qreal radians = qDegreesToRadians(pose.uprightAngle);
        const qreal cosine = qCos(radians), sine = qSin(radians);
        qreal minX = image.width(), maxX = -minX, maxY = -image.height();
        int pixels = 0;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
            {
                const QColor color = image.pixelColor(x, y);
                if (color.green() <= 150 || color.blue() <= 150)
                    continue;
                const qreal dx = x + 0.5 - pose.anchor.x(), dy = y + 0.5 - pose.anchor.y();
                const qreal localX = cosine * dx + sine * dy;
                minX = qMin(minX, localX);
                maxX = qMax(maxX, localX);
                maxY = qMax(maxY, -sine * dx + cosine * dy);
                ++pixels;
            }
        std::printf("Map label angle %.0f: center %.2f, bottom %.2f\n", pose.angle, (minX + maxX) / 2, maxY);
        if (!check(pixels > 30 && qAbs((minX + maxX) / 2) <= 3.0,
                   "Rendered label pixels must be horizontally centered about the feature in label-local space")
            || !check(maxY <= -4.0,
                      "Rendered label pixels must stay above the point marker or road, including reversed angles"))
            return 1;
        previousSize = pose.pixelSize;
    }
    return check(item->reuseChecked && item->reusePassed,
                 "Changing a centered label's anchor or angle must reuse its cached glyph node")
               ? 0
               : 1;
}

int testOverlayRendering()
{
    QQuickWindow window;
    window.setPosition(100, 100);
    window.resize(180, 90);
    auto* item = new OverlayParityItem;
    item->setParentItem(window.contentItem());
    item->setSize(QSizeF(180, 90));
    window.show();
    QEventLoop exposure;
    QTimer::singleShot(500, &exposure, &QEventLoop::quit);
    exposure.exec();
    if (!window.isExposed() || window.rendererInterface()->graphicsApi() != QSGRendererInterface::OpenGL)
    {
        std::fprintf(stderr, "Skipping overlay comparison: no exposed OpenGL window\n");
        return 77;
    }
    const auto capture = [&](bool cached) {
        item->cached = cached;
        item->update();
        return window.grabWindow().convertToFormat(QImage::Format_RGB32);
    };
    for (int version = 0; version < 2; ++version)
    {
        if (version)
        {
            item->label = QStringLiteral("Updated label");
            item->pixelSize = 24;
            item->textColor = QColor(20, 180, 220, 210);
        }
        QImage reference;
        if (!version)
            reference = capture(false);
        const QImage actual = capture(true);
        if (version)
            reference = capture(false);
        if (!check(!reference.isNull() && reference.size() == actual.size(),
                   "Overlay comparison must render both paths"))
            return 1;
        size_t differences = 0, coverage = 0;
        for (int y = 0; y < actual.height(); ++y)
            for (int x = 0; x < actual.width(); ++x)
            {
                differences += reference.pixel(x, y) != actual.pixel(x, y);
                coverage +=
                    reference.pixel(x, y) != reference.pixel(0, 0) || actual.pixel(x, y) != reference.pixel(0, 0);
            }
        std::printf("Cached overlay version %d: %zu / %zu differing pixels\n", version, differences, coverage);
        if (!check(coverage > 0 && differences <= coverage / 100,
                   "Cached text must preserve rotated baselines, transparency and paint order within 1%"))
            return 1;
    }
    return item->reusePassed ? 0 : 1;
}
}  // namespace

int main(int argc, char* argv[])
{
    qputenv("QSG_RENDER_LOOP", "basic");
#if defined(Q_OS_UNIX) && !defined(Q_OS_DARWIN)
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM") && qEnvironmentVariableIsEmpty("DISPLAY")
        && qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
#endif
    QGuiApplication app(argc, argv);
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);

    const QStringList arguments = app.arguments();
    QString baselineDirectory;
    const int baselineArgument = arguments.indexOf(QStringLiteral("--baseline-output"));
    if (baselineArgument >= 0)
    {
        if (baselineArgument + 1 >= arguments.size() || arguments[baselineArgument + 1].startsWith(QLatin1String("--"))
            || arguments[baselineArgument + 1].isEmpty()
            || (!arguments.contains(QStringLiteral("--full-map"))
                && !arguments.contains(QStringLiteral("--full-map-vsync"))))
        {
            qCritical() << "--baseline-output requires a directory and --full-map or --full-map-vsync";
            return 1;
        }
        baselineDirectory = arguments[baselineArgument + 1];
    }
    QOpenGLContext context;
    if (!context.create())
    {
        std::fprintf(stderr, "Skipping flight trail rendering test: no OpenGL context\n");
        return 77;
    }
    if (app.arguments().contains(QStringLiteral("--full-map")))
        return testFullMap(false, baselineDirectory);
    if (app.arguments().contains(QStringLiteral("--full-map-vsync")))
        return testFullMap(true, baselineDirectory);
    if (app.arguments().contains(QStringLiteral("--overlay")))
        return testOverlayRendering();
    if (app.arguments().contains(QStringLiteral("--labels")))
        return testMapLabelRendering();
    if (app.arguments().contains(QStringLiteral("--road-alpha")))
        return testRoadAlphaRendering(TSDWindow::MINOR_ROADS);
    if (app.arguments().contains(QStringLiteral("--motorway-alpha")))
        return testRoadAlphaRendering(TSDWindow::MOTOR_WAYS);
    if (app.arguments().contains(QStringLiteral("--main-road-alpha")))
        return testRoadAlphaRendering(TSDWindow::MAIN_ROADS);
    if (app.arguments().contains(QStringLiteral("--alpha")))
        return testColorAlphaRendering();

    FlightLayerParser parser(FlightLayerParser::Trails);
    TrackedAircraft first;
    first.history = {{0.0, 20.0, {}}, {0.0, 70.0, {}}};
    TrackedAircraft second;
    second.history = {{0.0, 100.0, {}}, {0.0, 150.0, {}}};
    TrackedAircraft stationary;
    stationary.history = {{0.0, 85.0, {}}, {0.0, 85.0, {}}};
    parser.setTable({{QStringLiteral("first"), first},
                     {QStringLiteral("second"), second},
                     {QStringLiteral("stationary"), stationary}});
    LayerParser::Options options;
    options.baseProperty.mapBuildScale = 1;

    auto viewModel = std::make_shared<MapViewModel>();
    BusInfoService bus;
    FlightTrackingService flight;
    TSDWindow backend(&bus, &flight, viewModel);
    if (!testStaticLineLayers(backend) || !testHiddenCategories(backend))
        return 1;
    const std::uint64_t mask = TSDWindow::FLIGHT_TRAILS | TSDWindow::BUS_ROUTES;
    TestLayer trails(TSDWindow::FLIGHT_TRAILS, mask, backend, parser.parse(options));

    LayerGeometry busGeometry;
    busGeometry.vertices = {{20, 20, 0}, {150, 20, 0}};
    busGeometry.rings = {0, 2};
    busGeometry.renderType = {SHPT_ARC};
    TestLayer busLine(TSDWindow::BUS_ROUTES, mask, backend, std::move(busGeometry));

    QQuickWindow window;
    window.setPosition(-30000, -30000);
    window.resize(180, 90);
    auto* item = new TrailItem({&trails, &busLine});
    item->setParentItem(window.contentItem());
    item->setSize(QSizeF(180, 90));
    window.show();
    QGuiApplication::processEvents();
    const auto capture = [&window]() {
        return window.grabWindow().scaled(180, 90).convertToFormat(QImage::Format_RGB32);
    };
    const QImage image = capture();
    if (window.rendererInterface()->graphicsApi() != QSGRendererInterface::OpenGL)
    {
        std::fprintf(stderr, "Skipping flight trail rendering test: no OpenGL scene graph\n");
        return 77;
    }
    if (!check(!image.isNull(), "Flight trail scene did not render"))
        return 1;

    const QColor background = image.pixelColor(10, 20);
    const QColor oldEnd = image.pixelColor(25, 20);
    const QColor newEnd = image.pixelColor(65, 20);
    const QColor oldSecond = image.pixelColor(105, 20);
    const QColor newSecond = image.pixelColor(145, 20);
    if (!check(newEnd.red() > oldEnd.red() + 40 && oldEnd.red() > background.red(),
               "Flight trail must fade from the oldest position toward the aircraft")
        || !check(newSecond.red() > oldSecond.red() + 40 && oldSecond.red() > background.red(),
                  "Each flight trail must have its own fade")
        || !check(image.pixelColor(85, 19) == background && image.pixelColor(85, 20) == background,
                  "Separate flight trails must not be joined")
        || !check(image.pixelColor(45, 19) != background && image.pixelColor(45, 20) != background
                      && image.pixelColor(45, 18) == background && image.pixelColor(45, 21) == background,
                  "Flight trails must be two pixels wide")
        || !check(image.pixelColor(25, 40).green() > background.green() + 40
                      && qAbs(image.pixelColor(25, 40).green() - image.pixelColor(145, 40).green()) <= 2,
                  "Other line layers must not acquire the trail fade"))
        return 1;

    item->setView(0.5);
    const QImage zoomed = capture();
    if (!check(!zoomed.isNull(), "Zoomed flight trail scene did not render"))
        return 1;
    const QColor zoomedBackground = zoomed.pixelColor(85, 20);
    if (!check(zoomed.pixelColor(22, 19) != zoomedBackground && zoomed.pixelColor(22, 20) != zoomedBackground
                   && zoomed.pixelColor(22, 18) == zoomedBackground && zoomed.pixelColor(22, 21) == zoomedBackground,
               "Flight trail width must remain constant while zooming"))
        return 1;

    item->setView(1.0, 90);
    const QImage rotated = capture();
    if (!check(!rotated.isNull(), "Rotated flight trail scene did not render"))
        return 1;
    const QColor rotatedBackground = rotated.pixelColor(100, 25);
    if (!check(rotated.pixelColor(79, 25) != rotatedBackground && rotated.pixelColor(80, 25) != rotatedBackground
                   && rotated.pixelColor(78, 25) == rotatedBackground && rotated.pixelColor(81, 25) == rotatedBackground
                   && rotated.pixelColor(80, 65).red() > rotated.pixelColor(80, 25).red() + 40,
               "Rotating the map must preserve trail width and fade direction"))
        return 1;
    return 0;
}
