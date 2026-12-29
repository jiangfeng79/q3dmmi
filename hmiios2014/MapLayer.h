#ifndef MAPLAYER_H
#define MAPLAYER_H

#include <QList>
#include <QMutex>
#include <QObject>
#include <QPointF>
#include <QSet>
#include <QString>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>

#include "layerGeometry.h"
#include "layerParser.h"

class TSDWindow;
class QThread;

struct MapLayerRenderContext
{
    qreal retinaScale;
    int width;
    int height;
    std::function<QPointF(double, double)> wgs84ToScreen;
    std::function<void(int, int, const QString&)> renderText;
    std::function<void(const QPointF&, const QString&, qreal, bool)> renderMapLabel;
    qreal textAscent;
    qreal textDescent;
};

class MapLayer : public QObject
{
    Q_OBJECT

public:
    enum class FillMode
    {
        None,
        Fill,
        Substract
    };

    MapLayer(std::uint64_t id, std::uint64_t textId, LayerParser* parser, const std::uint64_t& displayMask,
             TSDWindow& window, FillMode fillMode = FillMode::None);
    MapLayer(const char* fileName, std::uint64_t id, std::uint64_t textId, LayerParser* parser,
             const std::uint64_t& displayMask, TSDWindow& window, FillMode fillMode = FillMode::None);
    virtual ~MapLayer();

    MapLayer(const MapLayer&) = delete;
    MapLayer& operator=(const MapLayer&) = delete;

    virtual void buildLayer(const MapProperty& baseProperty, int layerDepth = 0);
    virtual void drawText(const MapLayerRenderContext& context) const;

    LayerParser* parser() const { return m_parser; }
    std::uint64_t id() const { return m_id; }
    FillMode fillMode() const { return m_fillMode; }
    bool isVisible() const { return m_id & m_displayMask; }

    // Features in these categories are neither drawn nor labelled. Call from the GUI thread.
    void setHiddenCategories(const QSet<QString>& categories)
    {
        if (categories == m_hiddenCategories)
            return;
        m_hiddenCategories = categories;
        ++m_filterRevision;
    }
    const QSet<QString>& hiddenCategories() const { return m_hiddenCategories; }
    int filterRevision() const { return m_filterRevision; }

    // The scene-graph update reads this while a worker may publish a new
    // geometry, so it is an immutable heap object behind an atomic pointer.
    //
    // Returns the shared_ptr by value so the caller holds a reference for as
    // long as it uses the geometry; this keeps the object alive even if a
    // concurrent publish replaces it.
    std::shared_ptr<const LayerGeometry> geometry() const { return m_geometry.load(std::memory_order_acquire); }

    MapProperty m_property;
    QString m_fileName;
    QString m_layerName;
    LayerParser* m_parser;

signals:
    void geometryPublished();

protected:
    // ------------------------------------------------------------------
    // Geometry double-buffering (thread-safety)
    //
    // buildLayer() parses on a worker thread and then publishes the result
    // back on the render thread, while draw() reads the geometry every frame.
    // To avoid a data race we keep the geometry as an immutable heap object
    // behind a std::atomic pointer: publishGeometry() builds a fresh object
    // and stores its pointer with a release store; geometry() loads it with
    // an acquire load. The old object is freed only once no reader holds a
    // reference (shared_ptr refcount), so a reader never sees a half-built
    // geometry and never frees memory it is still using.
    // ------------------------------------------------------------------
    void publishGeometry(LayerGeometry geometry);
    void startWorker(std::function<void()> work);

    std::uint64_t m_id;
    std::uint64_t m_textId;
    const std::uint64_t& m_displayMask;
    TSDWindow& m_window;
    FillMode m_fillMode;
    QSet<QString> m_hiddenCategories;
    int m_filterRevision = 0;
    QMutex m_workerMutex;
    QList<QThread*> m_workerThreads;

    std::atomic<std::shared_ptr<const LayerGeometry>> m_geometry{std::make_shared<const LayerGeometry>()};
};

class BaseMapLayer : public MapLayer
{
public:
    BaseMapLayer(const char* fileName, std::uint64_t id, std::uint64_t textId, LayerParser* parser,
                 const std::uint64_t& displayMask, TSDWindow& window, FillMode fillMode = FillMode::Fill);
    void buildLayer(const MapProperty& baseProperty, int layerDepth = 0) override;
};

class StaticMapLayer : public MapLayer
{
public:
    using MapLayer::MapLayer;
};

class LiveMapLayer : public MapLayer
{
public:
    enum class LabelStyle
    {
        Default,
        Flight,
        Bus
    };

    LiveMapLayer(std::uint64_t id, std::uint64_t textId, LayerParser* parser, const std::uint64_t& displayMask,
                 TSDWindow& window, LabelStyle labelStyle = LabelStyle::Default, FillMode fillMode = FillMode::None);

    void rebuild(const MapProperty& baseProperty, float scale);
    void drawText(const MapLayerRenderContext& context) const override;
    // Bumps the input generation so an in-flight parse can detect that its
    // inputs (routes / snapshot / scale) changed and discard a stale result.
    void markDirty()
    {
        m_dirty = true;
        ++m_generation;
    }
    bool isDirty() const { return m_dirty; }

private:
    bool m_dirty = false;
    // True while a worker-thread parse is running. Atomic because the worker
    // thread clears it and the render thread reads it in rebuild().
    std::atomic<bool> m_rebuildInFlight{false};
    float m_lastScale = 0.0f;
    // Monotonic counter bumped by markDirty(). A parse captures the value at
    // start and discards its result if it has advanced (inputs changed).
    // Atomic because the render thread bumps it while a worker reads it.
    std::atomic<std::uint64_t> m_generation{0};
    LabelStyle m_labelStyle;
};

#endif  // MAPLAYER_H