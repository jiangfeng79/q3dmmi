#include "TerrainRoadGeometry.h"

#include <QDebug>
#include <QtConcurrent/QtConcurrentRun>

#include <cstring>
#include <new>
#include <stdexcept>

#include "busLayerParser.h"

namespace
{
std::shared_ptr<const LayerGeometry> layerSource(const TerrainRoadSources& sources, int type)
{
    switch (type)
    {
        case 0: return sources.mainRoads;
        case 1: return sources.minorRoads;
        case 2: return sources.motorWays;
        case 3: return sources.railways;
        case 6: return sources.airWays;
    }
    return {};
}

bool isBusRoute(int type)
{
    return type == 4 || type == 5;
}
}  // namespace

TerrainRoadGeometry::TerrainRoadGeometry(QQuick3DObject* parent) : QQuick3DGeometry(parent)
{
    setStride(6 * sizeof(float));
    setPrimitiveType(PrimitiveType::Triangles);
    addAttribute(Attribute::PositionSemantic, 0, Attribute::F32Type);
    addAttribute(Attribute::NormalSemantic, 3 * sizeof(float), Attribute::F32Type);
    addAttribute(Attribute::IndexSemantic, 0, Attribute::U32Type);
    connect(&m_watcher, &QFutureWatcher<TerrainRoadMesh>::finished, this, [this] {
        if (m_runningRevision != m_revision)
        {
            m_busy = false;
            emit busyChanged();
            if (m_enabled)
                startGeneration();
            return;
        }
        const auto result = m_watcher.result();
        m_busy = false;
        emit busyChanged();
        if (!result.error.isEmpty())
        {
            reportError(result.error);
            return;
        }
        if (result.cancelled)
        {
            reportError(QStringLiteral("Road generation was cancelled unexpectedly"));
            return;
        }
        try
        {
            QByteArray vertices;
            QByteArray indices;
            if (result.mesh)
            {
                vertices.resize(static_cast<qsizetype>(result.mesh->vertices().size()) * 6 * sizeof(float));
                for (std::size_t i = 0; i < result.mesh->vertices().size(); ++i)
                {
                    const auto& vertex = result.mesh->vertices()[i];
                    const float packed[]{vertex.position.x(), vertex.position.y(), vertex.position.z(),
                                         vertex.normal.x(),   vertex.normal.y(),   vertex.normal.z()};
                    std::memcpy(vertices.data() + i * sizeof(packed), packed, sizeof(packed));
                }
                indices = QByteArray(reinterpret_cast<const char*>(result.mesh->indices().data()),
                                     static_cast<qsizetype>(result.mesh->indices().size()) * sizeof(std::uint32_t));
            }
            setVertexData(vertices);
            setIndexData(indices);
            setBounds(result.mesh ? result.mesh->boundsMinimum() : QVector3D(),
                      result.mesh ? result.mesh->boundsMaximum() : QVector3D());
            update();
        }
        catch (const std::bad_alloc& error)
        {
            reportError(QString::fromUtf8(error.what()));
            return;
        }
        if (result.skippedSegments)
            qWarning() << "Road pieces outside terrain coverage:" << result.skippedSegments;
        m_dirty = false;
        ++m_generationCount;
        emit meshChanged();
    });
}

TerrainRoadGeometry::~TerrainRoadGeometry()
{
    if (m_cancel)
        m_cancel->store(true);
}

void TerrainRoadGeometry::componentComplete()
{
    QQuick3DGeometry::componentComplete();
    invalidate();
}

void TerrainRoadGeometry::setTerrain(TerrainGeometry* terrain)
{
    if (m_terrain == terrain)
        return;
    if (m_terrain)
        disconnect(m_terrain, nullptr, this, nullptr);
    m_terrain = terrain;
    if (m_terrain)
        connect(m_terrain, &TerrainGeometry::meshChanged, this, &TerrainRoadGeometry::invalidate);
    emit inputsChanged();
    invalidate();
}

void TerrainRoadGeometry::setSources(const QVariant& sources)
{
    if (!sources.canConvert<TerrainRoadSources>())
    {
        reportError(QStringLiteral("Road geometry requires immutable layer snapshots"));
        return;
    }
    const auto next = sources.value<TerrainRoadSources>();
    if (m_sources.canConvert<TerrainRoadSources>())
    {
        const auto current = m_sources.value<TerrainRoadSources>();
        if (current.mainRoads == next.mainRoads && current.minorRoads == next.minorRoads
            && current.motorWays == next.motorWays && current.railways == next.railways
            && current.busRoutes == next.busRoutes && current.roadGraph == next.roadGraph
            && current.airWays == next.airWays)
            return;
        const auto currentLayer = layerSource(current, m_roadType);
        const auto nextLayer = layerSource(next, m_roadType);
        if ((!isBusRoute(m_roadType) && currentLayer == nextLayer)
            || (isBusRoute(m_roadType) && current.busRoutes == next.busRoutes && current.roadGraph == next.roadGraph))
        {
            m_sources = sources;
            emit inputsChanged();
            return;
        }
    }
    m_sources = sources;
    emit inputsChanged();
    invalidate();
}

void TerrainRoadGeometry::setRoadType(int type)
{
    if (type < 0 || type > 6)
    {
        reportError(QStringLiteral("Unknown road layer"));
        return;
    }
    if (m_roadType == type)
        return;
    m_roadType = type;
    emit inputsChanged();
    invalidate();
}

void TerrainRoadGeometry::setEnabled(bool enabled)
{
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    emit inputsChanged();
    if (!isComponentComplete())
        return;
    if (!enabled && m_busy)
    {
        ++m_revision;
        m_cancel->store(true);
    }
    else if (enabled && !m_busy && m_dirty)
        startGeneration();
}

void TerrainRoadGeometry::invalidate()
{
    if (!isComponentComplete())
        return;
    m_dirty = true;
    ++m_revision;
    if (m_busy)
    {
        m_cancel->store(true);
        return;
    }
    if (m_enabled)
        startGeneration();
}

void TerrainRoadGeometry::startGeneration()
{
    if (!m_terrain || !m_terrain->mesh() || !m_sources.canConvert<TerrainRoadSources>())
        return;
    const auto sources = m_sources.value<TerrainRoadSources>();
    const auto source = layerSource(sources, m_roadType);
    const bool busRoute = isBusRoute(m_roadType);
    if ((!busRoute && !source) || (busRoute && !sources.busRoutes))
    {
        reportError(QStringLiteral("Road layer snapshot is missing"));
        return;
    }
    const auto terrain = m_terrain->sceneMeshes();
    const auto mapProperty = m_terrain->sceneMapProperty();
    const int roadType = m_roadType;
    const float width = roadType == 0                    ? 8.0f
                        : roadType == 1                  ? 5.0f
                        : roadType == 2 || roadType == 6 ? 14.0f
                        : busRoute                       ? 32.0f
                                                         : 8.0f;
    m_runningRevision = m_revision;
    m_cancel = std::make_shared<std::atomic<bool>>(false);
    const auto cancelled = m_cancel;
    m_busy = true;
    emit busyChanged();
    m_watcher.setFuture(QtConcurrent::run([source, sources, terrain, mapProperty, roadType, width, cancelled] {
        TerrainRoadMesh result;
        try
        {
            if (isBusRoute(roadType))
            {
                QList<BusRoute> directionRoutes;
                for (const BusRoute& route : *sources.busRoutes)
                    if (route.direction == roadType - 3)
                        directionRoutes.append(route);
                if (directionRoutes.isEmpty())
                    return result;
                BusLayerParser parser(BusLayerParser::RouteLines);
                parser.setRoutes(directionRoutes);
                parser.setRoadGraph(sources.roadGraph.get());
                parser.setCancellation(cancelled.get());
                LayerParser::Options options;
                options.baseProperty = mapProperty;
                const auto routed = parser.parse(options);
                if (cancelled->load())
                {
                    result.cancelled = true;
                    return result;
                }
                result = generateTerrainRoads(routed, terrain, width, cancelled.get(), roadType == 4 ? 4.0f : 5.0f);
            }
            else
                result = generateTerrainRoads(*source, terrain, width, cancelled.get(), roadType == 6 ? 3.0f : 2.0f);
        }
        catch (const std::invalid_argument& error)
        {
            result.error = QString::fromUtf8(error.what());
        }
        catch (const std::length_error& error)
        {
            result.error = QString::fromUtf8(error.what());
        }
        catch (const std::runtime_error& error)
        {
            result.error = QString::fromUtf8(error.what());
        }
        catch (const std::bad_alloc& error)
        {
            result.error = QString::fromUtf8(error.what());
        }
        return result;
    }));
}

void TerrainRoadGeometry::reportError(const QString& message)
{
    m_error = message;
    qWarning().noquote() << "Unable to generate 3D roads:" << message;
    emit errorChanged();
}
