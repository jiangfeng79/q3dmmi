#include "MapLayer.h"

#include <QMutexLocker>
#include <QThread>

#include "TSDWindow.h"

MapLayer::MapLayer(std::uint64_t id, std::uint64_t textId, LayerParser* parser, const std::uint64_t& displayMask,
                   TSDWindow& window, FillMode fillMode)
    : m_parser(parser), m_id(id), m_textId(textId), m_displayMask(displayMask), m_window(window), m_fillMode(fillMode)
{
    m_property.scale = 0.1f;
}

MapLayer::MapLayer(const char* fileName, std::uint64_t id, std::uint64_t textId, LayerParser* parser,
                   const std::uint64_t& displayMask, TSDWindow& window, FillMode fillMode)
    : m_fileName(fileName),
      m_parser(parser),
      m_id(id),
      m_textId(textId),
      m_displayMask(displayMask),
      m_window(window),
      m_fillMode(fillMode)
{
    m_property.scale = 0.1f;
}

MapLayer::~MapLayer()
{
    QList<QThread*> workers;
    {
        QMutexLocker lock(&m_workerMutex);
        workers = m_workerThreads;
    }
    for (QThread* worker : workers)
    {
        worker->wait();
    }
    delete m_parser;
}

void MapLayer::startWorker(std::function<void()> work)
{
    auto* thread = QThread::create(std::move(work));
    thread->setParent(this);
    {
        QMutexLocker lock(&m_workerMutex);
        m_workerThreads.append(thread);
    }
    connect(thread, &QThread::finished, this, [this, thread] {
        {
            QMutexLocker lock(&m_workerMutex);
            m_workerThreads.removeOne(thread);
        }
        thread->deleteLater();
    });
    thread->start();
}

void MapLayer::buildLayer(const MapProperty& baseProperty, int layerDepth)
{
    if (!m_parser)
        return;

    LayerParser::Options options;
    options.baseProperty = baseProperty;
    options.layerDepth = layerDepth;
    options.useWgs84BuildTransform = (m_id == TSDWindow::MAN_MADE || m_id == TSDWindow::MRT);

    startWorker([this, options] {
        LayerGeometry parsed = m_parser->parse(options);

        QMetaObject::invokeMethod(
            this,
            [this, parsed = std::move(parsed)]() mutable {
                // Publish atomically so the draw path (which may be running
                // concurrently) always sees a complete geometry.
                publishGeometry(std::move(parsed));
                m_property = geometry()->property;
                m_window.renderLater();
            },
            Qt::QueuedConnection);
    });
}

void MapLayer::publishGeometry(LayerGeometry geometry)
{
    auto next = std::make_shared<const LayerGeometry>(std::move(geometry));
    m_geometry.store(std::move(next), std::memory_order_release);
    emit geometryPublished();
}

void MapLayer::drawText(const MapLayerRenderContext& context) const
{
    if (!(m_textId & m_displayMask))
        return;
    const auto geoPtr = geometry();
    const LayerGeometry& geo = *geoPtr;
    for (const Label& label : geo.labels)
    {
        if (label.category >= 0 && label.category < static_cast<int>(geo.categories.size())
            && m_hiddenCategories.contains(QString::fromStdString(geo.categories[label.category])))
            continue;
        const QPointF point = context.wgs84ToScreen(label.longitude, label.latitude);
        if (point.x() > 0 && point.x() < context.width * context.retinaScale && point.y() > 0
            && point.y() < context.height * context.retinaScale && !label.text.empty())
        {
            const QString text = QString::fromStdString(label.text);
            context.renderMapLabel(point, text, label.angle, label.followsMapRotation || label.angle != 0.0f);
        }
    }
}

BaseMapLayer::BaseMapLayer(const char* fileName, std::uint64_t id, std::uint64_t textId, LayerParser* parser,
                           const std::uint64_t& displayMask, TSDWindow& window, FillMode fillMode)
    : MapLayer(fileName, id, textId, parser, displayMask, window, fillMode)
{
}

void BaseMapLayer::buildLayer(const MapProperty& baseProperty, int layerDepth)
{
    if (!m_parser)
        return;
    if (m_id == TSDWindow::DisplayMaskBits::COASTAL)
    {
        publishGeometry(m_parser->parseBase());
        m_property = geometry()->property;
        return;
    }

    MapLayer::buildLayer(baseProperty, layerDepth);
}

LiveMapLayer::LiveMapLayer(std::uint64_t id, std::uint64_t textId, LayerParser* parser,
                           const std::uint64_t& displayMask, TSDWindow& window, LabelStyle labelStyle,
                           FillMode fillMode)
    : MapLayer(id, textId, parser, displayMask, window, fillMode), m_labelStyle(labelStyle)
{
}

void LiveMapLayer::rebuild(const MapProperty& baseProperty, float scale)
{
    if (!m_parser)
        return;

    if (m_lastScale != scale)
    {
        m_lastScale = scale;
        m_parser->setScale(scale);
        m_dirty = true;
        ++m_generation;  // inputs changed: invalidate any in-flight parse
    }

    if (!m_dirty)
        return;

    // A parse is already running on a worker thread. Don't spawn another (it
    // would flood threads while zooming). The in-flight parse captured an older
    // generation, so when it finishes it will discard its result and leave
    // m_dirty set; the next frame then starts a fresh parse with the new inputs.
    if (m_rebuildInFlight.load(std::memory_order_acquire))
        return;

    LayerParser::Options options;
    options.baseProperty = baseProperty;
    options.useWgs84BuildTransform = true;

    const std::uint64_t generation = m_generation.load(std::memory_order_relaxed);
    m_rebuildInFlight.store(true, std::memory_order_release);

    startWorker([this, options, generation] {
        // Heavy work (e.g. road-network routing) runs off the render thread.
        LayerGeometry parsed = m_parser->parse(options);

        QMetaObject::invokeMethod(
            this,
            [this, parsed = std::move(parsed), generation]() mutable {
                m_rebuildInFlight.store(false, std::memory_order_release);

                // Inputs changed while we were parsing: throw away the stale
                // result and keep m_dirty set so the next frame re-parses.
                if (generation != m_generation.load(std::memory_order_relaxed))
                    return;

                publishGeometry(std::move(parsed));
                m_property = geometry()->property;
                m_dirty = false;
                m_window.renderLater();
            },
            Qt::QueuedConnection);
    });
}

void LiveMapLayer::drawText(const MapLayerRenderContext& context) const
{
    if (m_labelStyle == LabelStyle::Default)
    {
        MapLayer::drawText(context);
        return;
    }

    if (!(m_textId & m_displayMask))
        return;

    const auto geoPtr = geometry();
    const LayerGeometry& geo = *geoPtr;
    for (const Label& label : geo.labels)
    {
        const QPointF point = context.wgs84ToScreen(label.longitude, label.latitude);
        if (point.x() <= 0 || point.x() >= context.width * context.retinaScale || point.y() <= 0
            || point.y() >= context.height * context.retinaScale || label.text.empty())
            continue;

        const QString full = QString::fromStdString(label.text);
        const int lineHeight = 12 * context.retinaScale;
        const int left = static_cast<int>(point.x()) + 10 * context.retinaScale;
        const int top = static_cast<int>(point.y()) - 30;

        if (m_labelStyle == LabelStyle::Flight)
        {
            // Two rows: callsign on top, barometric altitude below.
            const int separator = full.indexOf(' ');
            const QString callsign = separator >= 0 ? full.left(separator) : full;
            const QString altitude = separator >= 0 ? full.mid(separator + 1) : QString();
            // Center the text block's ascent-to-descent bounds on the aircraft.
            const int flightTop = qRound(point.y() + (context.textAscent - context.textDescent
                                                      - (altitude.isEmpty() ? 0 : lineHeight)) / 2.0);

            context.renderText(left, flightTop, callsign);
            if (!altitude.isEmpty())
                context.renderText(left, flightTop + lineHeight, altitude);
        }
        else  // Bus
        {
            // Two rows: service/queue on top, ETA + load/type below.
            const int separator = full.indexOf(QStringLiteral(": "));
            const QString service = separator >= 0 ? full.left(separator) : full;
            const QString detail = separator >= 0 ? full.mid(separator + 2) : QString();

            context.renderText(left, top, service);
            if (!detail.isEmpty())
                context.renderText(left, top + lineHeight, detail);
        }
    }
}