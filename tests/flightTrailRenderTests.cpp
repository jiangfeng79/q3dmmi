#include "BusInfoService.h"
#include "FlightTrackingService.h"
#include "MapLayer.h"
#include "MapViewModel.h"
#include "SceneGraphMapRenderer.h"
#include "TSDWindow.h"
#include "flightLayerParser.h"

#include <QGuiApplication>
#include <QImage>
#include <QOpenGLContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSGRendererInterface>

#include <cstdio>
#include <memory>
#include <utility>

namespace
{
class TestLayer : public MapLayer
{
public:
    TestLayer(std::uint64_t id, const std::uint64_t& mask, TSDWindow& backend, LayerGeometry geometry)
        : MapLayer(id, 0, nullptr, mask, backend)
    {
        publishGeometry(std::move(geometry));
    }
};

class TrailItem : public QQuickItem
{
public:
    explicit TrailItem(const QVector<MapLayer*>& layers) : m_layers(layers)
    {
        setFlag(ItemHasContents);
    }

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
        return SceneGraphMapRenderer::update(oldNode, m_layers, nullptr, size(), matrix, m_scale,
                                             false, window()->effectiveDevicePixelRatio());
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
}

int main(int argc, char* argv[])
{
    qputenv("QSG_RENDER_LOOP", "basic");
#if defined(Q_OS_UNIX) && !defined(Q_OS_DARWIN)
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM") && qEnvironmentVariableIsEmpty("DISPLAY") &&
        qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
#endif
    QGuiApplication app(argc, argv);
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);

    QOpenGLContext context;
    if (!context.create())
    {
        std::fprintf(stderr, "Skipping flight trail rendering test: no OpenGL context\n");
        return 77;
    }

    FlightLayerParser parser(FlightLayerParser::Trails);
    TrackedAircraft first;
    first.history = {{0.0, 20.0, {}}, {0.0, 70.0, {}}};
    TrackedAircraft second;
    second.history = {{0.0, 100.0, {}}, {0.0, 150.0, {}}};
    TrackedAircraft stationary;
    stationary.history = {{0.0, 85.0, {}}, {0.0, 85.0, {}}};
    parser.setTable({{QStringLiteral("first"), first}, {QStringLiteral("second"), second},
                     {QStringLiteral("stationary"), stationary}});
    LayerParser::Options options;
    options.baseProperty.mapBuildScale = 1;

    auto viewModel = std::make_shared<MapViewModel>();
    BusInfoService bus;
    FlightTrackingService flight;
    TSDWindow backend(&bus, &flight, viewModel);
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
               "Flight trail must fade from the oldest position toward the aircraft") ||
        !check(newSecond.red() > oldSecond.red() + 40 && oldSecond.red() > background.red(),
               "Each flight trail must have its own fade") ||
        !check(image.pixelColor(85, 19) == background && image.pixelColor(85, 20) == background,
               "Separate flight trails must not be joined") ||
        !check(image.pixelColor(45, 19) != background && image.pixelColor(45, 20) != background &&
                   image.pixelColor(45, 18) == background && image.pixelColor(45, 21) == background,
               "Flight trails must be two pixels wide") ||
        !check(image.pixelColor(25, 40).green() > background.green() + 40 &&
                   qAbs(image.pixelColor(25, 40).green() - image.pixelColor(145, 40).green()) <= 2,
               "Other line layers must not acquire the trail fade"))
        return 1;

    item->setView(0.5);
    const QImage zoomed = capture();
    if (!check(!zoomed.isNull(), "Zoomed flight trail scene did not render"))
        return 1;
    const QColor zoomedBackground = zoomed.pixelColor(85, 20);
    if (!check(zoomed.pixelColor(22, 19) != zoomedBackground && zoomed.pixelColor(22, 20) != zoomedBackground &&
                   zoomed.pixelColor(22, 18) == zoomedBackground && zoomed.pixelColor(22, 21) == zoomedBackground,
               "Flight trail width must remain constant while zooming"))
        return 1;

    item->setView(1.0, 90);
    const QImage rotated = capture();
    if (!check(!rotated.isNull(), "Rotated flight trail scene did not render"))
        return 1;
    const QColor rotatedBackground = rotated.pixelColor(100, 25);
    if (!check(rotated.pixelColor(79, 25) != rotatedBackground &&
                   rotated.pixelColor(80, 25) != rotatedBackground &&
                   rotated.pixelColor(78, 25) == rotatedBackground &&
                   rotated.pixelColor(81, 25) == rotatedBackground &&
                   rotated.pixelColor(80, 65).red() > rotated.pixelColor(80, 25).red() + 40,
               "Rotating the map must preserve trail width and fade direction"))
        return 1;
    return 0;
}
