#include "TerrainLandUseGeometry.h"

#include <QColor>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <set>
#include <shapefil.h>
#include <stdexcept>
#include <vector>

#include "CoastalTerrain.h"
#include "TerrainGeometry.h"
#include "TerrainRoads.h"
#include "geoTransform.h"
#include "landUseColors.h"
#include "polygonTessellator.h"

namespace
{
constexpr float landUseSurfaceOffset = 0.6f;
constexpr int vertexStrideFloats = 10;

struct ShapeHandles
{
    SHPHandle shape = nullptr;
    DBFHandle table = nullptr;

    ~ShapeHandles()
    {
        if (table)
            DBFClose(table);
        if (shape)
            SHPClose(shape);
    }
};

struct ShapeObjectDeleter
{
    void operator()(SHPObject* shape) const
    {
        if (shape)
            SHPDestroyObject(shape);
    }
};

TerrainLandUseResult generateLandUse(const CoastalTerrainMeshes& terrain, const MapProperty& mapProperty,
                                     const std::atomic<bool>* cancelled)
{
    TerrainLandUseResult result;
    if (!terrain.land)
        throw std::invalid_argument("Land-use polygons require a published land mesh");

    const QString fileBase = QDir::current().absoluteFilePath(QStringLiteral("sgMap/singapore.osm-landusages"));
    const QString shapeFile = fileBase + QStringLiteral(".shp");
    const QString tableFile = fileBase + QStringLiteral(".dbf");
    if (!QFileInfo::exists(shapeFile) || !QFileInfo::exists(tableFile))
        throw std::runtime_error(QStringLiteral("Land-use shapefile or attributes are missing under %1")
                                     .arg(QDir::toNativeSeparators(QFileInfo(fileBase).absolutePath()))
                                     .toStdString());
    const QByteArray shapePath = QFile::encodeName(fileBase + QStringLiteral(".shp"));
    const QByteArray tablePath = QFile::encodeName(fileBase + QStringLiteral(".dbf"));
    ShapeHandles handles;
    handles.shape = SHPOpen(shapePath.constData(), "rb");
    if (!handles.shape)
        throw std::runtime_error(QStringLiteral("Unable to open land-use shapefile: %1")
                                     .arg(QString::fromLocal8Bit(shapePath))
                                     .toStdString());
    handles.table = DBFOpen(tablePath.constData(), "rb");
    if (!handles.table)
        throw std::runtime_error(QStringLiteral("Unable to open land-use attributes: %1")
                                     .arg(QString::fromLocal8Bit(tablePath))
                                     .toStdString());

    int shapeCount = 0;
    int shapeType = 0;
    double minimum[4]{};
    double maximum[4]{};
    SHPGetInfo(handles.shape, &shapeCount, &shapeType, minimum, maximum);
    if (shapeType != SHPT_POLYGON || shapeCount != DBFGetRecordCount(handles.table))
        throw std::invalid_argument("Land-use shapefile geometry and attribute records do not match");

    const int typeField = DBFGetFieldIndex(handles.table, "type");
    if (typeField < 0)
        throw std::invalid_argument("Land-use attribute table has no type field");

    std::vector<QString> featureTypes;
    featureTypes.reserve(static_cast<std::size_t>(shapeCount));
    std::set<QString> categories;
    for (int record = 0; record < shapeCount; ++record)
    {
        if (cancelled && cancelled->load())
        {
            result.cancelled = true;
            return result;
        }
        const char* value = DBFReadStringAttribute(handles.table, record, typeField);
        const QString type = value ? QString::fromUtf8(value).trimmed() : QString();
        if (type.isEmpty())
            throw std::invalid_argument("Land-use polygon is missing its type");
        featureTypes.push_back(type);
        categories.insert(type);
    }

    const auto surfaceIndex = buildTerrainLandSurfaceIndex(terrain, cancelled);
    if (cancelled && cancelled->load())
    {
        result.cancelled = true;
        return result;
    }

    QHash<QString, QVector4D> colors;
    int categoryIndex = 0;
    for (const QString& category : categories)
    {
        const QColor color = landUseTypeColor(categoryIndex);
        colors.insert(category, QVector4D(color.redF(), color.greenF(), color.blueF(), 1.0f));
        ++categoryIndex;
    }

    std::vector<float> packedVertices;
    QMap<QString, std::vector<quint32>> typeIndices;
    std::set<QString> renderedCategories;
    QVector3D boundsMinimum(std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                            std::numeric_limits<float>::max());
    QVector3D boundsMaximum(std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(),
                            std::numeric_limits<float>::lowest());

    for (int record = 0; record < shapeCount; ++record)
    {
        if (cancelled && cancelled->load())
        {
            result.cancelled = true;
            return result;
        }
        std::unique_ptr<SHPObject, ShapeObjectDeleter> shape(SHPReadObject(handles.shape, record));
        if (!shape)
            throw std::runtime_error(QStringLiteral("Unable to read land-use polygon %1").arg(record).toStdString());

        if (shape->nSHPType != SHPT_POLYGON || shape->nParts <= 0 || shape->nVertices < 3)
            throw std::invalid_argument("Land-use shapefile contains an invalid polygon");

        std::vector<Vertex> vertices;
        vertices.reserve(static_cast<std::size_t>(shape->nVertices));
        for (int i = 0; i < shape->nVertices; ++i)
        {
            if (!std::isfinite(shape->padfX[i]) || !std::isfinite(shape->padfY[i]))
                throw std::invalid_argument("Land-use polygon contains non-finite coordinates");
            vertices.push_back({X_METRE_COORD_TO_MAP_COORD(shape->padfX[i], mapProperty),
                                Y_METRE_COORD_TO_MAP_COORD(shape->padfY[i], mapProperty), 0.0f});
        }

        std::vector<PolygonRingRange> rings;
        rings.reserve(static_cast<std::size_t>(shape->nParts));
        for (int part = 0; part < shape->nParts; ++part)
        {
            const int start = shape->panPartStart[part];
            int end = part + 1 < shape->nParts ? shape->panPartStart[part + 1] : shape->nVertices;
            if (start < 0 || end > shape->nVertices || end < start)
                throw std::invalid_argument("Land-use polygon contains invalid ring bounds");
            if (end - start > 1 && shape->padfX[start] == shape->padfX[end - 1]
                && shape->padfY[start] == shape->padfY[end - 1])
                --end;
            if (end - start >= 3)
                rings.push_back({start, end});
        }
        if (rings.empty())
            continue;

        const auto triangles = triangulatePolygonRings(vertices, rings);
        const QVector4D color = colors.value(featureTypes[static_cast<std::size_t>(record)]);
        const std::size_t firstVertex = packedVertices.size() / vertexStrideFloats;
        bool rendered = false;
        for (std::size_t i = 0; i + 2 < triangles.size(); i += 3)
        {
            if ((i & 1023U) == 0 && cancelled && cancelled->load())
            {
                result.cancelled = true;
                return result;
            }
            const std::array<QVector3D, 3> sourceTriangle{QVector3D(triangles[i].x, 0, -triangles[i].y),
                                                          QVector3D(triangles[i + 1].x, 0, -triangles[i + 1].y),
                                                          QVector3D(triangles[i + 2].x, 0, -triangles[i + 2].y)};
            const auto clipped = clipTriangleToTerrainLand(*surfaceIndex, sourceTriangle, cancelled);
            if (cancelled && cancelled->load())
            {
                result.cancelled = true;
                return result;
            }
            for (const auto& triangle : clipped)
            {
                for (const QVector3D& vertex : triangle)
                {
                    const QVector3D position = vertex + QVector3D(0, landUseSurfaceOffset, 0);
                    const float packed[]{position.x(), position.y(), position.z(), 0.0f,      1.0f,
                                         0.0f,         color.x(),    color.y(),    color.z(), color.w()};
                    packedVertices.insert(packedVertices.end(), std::begin(packed), std::end(packed));
                    for (int axis = 0; axis < 3; ++axis)
                    {
                        boundsMinimum[axis] = std::min(boundsMinimum[axis], position[axis]);
                        boundsMaximum[axis] = std::max(boundsMaximum[axis], position[axis]);
                    }
                }
                rendered = true;
            }
        }
        if (rendered)
        {
            const std::size_t endVertex = packedVertices.size() / vertexStrideFloats;
            if (endVertex > std::numeric_limits<quint32>::max())
                throw std::length_error("Land-use mesh exceeds the supported index range");
            auto& indices = typeIndices[featureTypes[static_cast<std::size_t>(record)]];
            const std::size_t previousSize = indices.size();
            indices.resize(previousSize + endVertex - firstVertex);
            std::iota(indices.begin() + previousSize, indices.end(), static_cast<quint32>(firstVertex));
            ++result.featureCount;
            renderedCategories.insert(featureTypes[static_cast<std::size_t>(record)]);
        }
    }

    if (packedVertices.empty())
        throw std::runtime_error("No land-use polygons overlap the generated terrain");
    if (packedVertices.size() > static_cast<std::size_t>(std::numeric_limits<qsizetype>::max()) / sizeof(float))
        throw std::length_error("Land-use mesh exceeds the supported size");

    result.vertices = QByteArray(reinterpret_cast<const char*>(packedVertices.data()),
                                 static_cast<qsizetype>(packedVertices.size() * sizeof(float)));
    result.boundsMinimum = boundsMinimum;
    result.boundsMaximum = boundsMaximum;
    for (auto it = typeIndices.cbegin(); it != typeIndices.cend(); ++it)
    {
        if (it.value().size() > static_cast<std::size_t>(std::numeric_limits<qsizetype>::max()) / sizeof(quint32))
            throw std::length_error("Land-use index buffer exceeds the supported size");
        result.typeIndices.insert(it.key(), QByteArray(reinterpret_cast<const char*>(it.value().data()),
                                                       static_cast<qsizetype>(it.value().size() * sizeof(quint32))));
    }
    for (const QString& category : renderedCategories)
        result.typeLegend.append(QVariantMap{
            {QStringLiteral("type"), category},
            {QStringLiteral("color"),
             QColor::fromRgbF(colors.value(category).x(), colors.value(category).y(), colors.value(category).z())}});
    return result;
}
}  // namespace

TerrainLandUseGeometry::TerrainLandUseGeometry(QQuick3DObject* parent) : QQuick3DGeometry(parent)
{
    setStride(vertexStrideFloats * sizeof(float));
    setPrimitiveType(PrimitiveType::Triangles);
    addAttribute(Attribute::PositionSemantic, 0, Attribute::F32Type);
    addAttribute(Attribute::NormalSemantic, 3 * sizeof(float), Attribute::F32Type);
    addAttribute(Attribute::ColorSemantic, 6 * sizeof(float), Attribute::F32Type);
    addAttribute(Attribute::IndexSemantic, 0, Attribute::U32Type);

    connect(&m_watcher, &QFutureWatcher<TerrainLandUseResult>::finished, this, [this] {
        if (m_runningRevision != m_revision)
        {
            m_busy = false;
            emit busyChanged();
            if (m_enabled)
                startGeneration();
            return;
        }

        const TerrainLandUseResult result = m_watcher.result();
        m_busy = false;
        emit busyChanged();
        if (!result.error.isEmpty())
        {
            reportError(result.error);
            return;
        }
        if (result.cancelled)
        {
            reportError(QStringLiteral("Land-use mesh generation was cancelled unexpectedly"));
            return;
        }
        m_allVertices = result.vertices;
        m_typeIndices = result.typeIndices;
        m_visibleVertexCount = 0;
        setVertexData({});
        setBounds(result.boundsMinimum, result.boundsMaximum);
        updateVisibleTypes();
        m_featureCount = result.featureCount;
        m_typeLegend = result.typeLegend;
        m_dirty = false;
        ++m_generationCount;
        if (!m_error.isEmpty())
        {
            m_error.clear();
            emit errorChanged();
        }
        emit meshChanged();
    });
}

void TerrainLandUseGeometry::setHiddenTypes(const QStringList& types)
{
    const QSet<QString> hidden(types.cbegin(), types.cend());
    if (hidden == m_hiddenTypes)
        return;
    m_hiddenTypes = hidden;
    updateVisibleTypes();
}

void TerrainLandUseGeometry::setTypeVisible(const QString& type, bool visible)
{
    if (!m_typeIndices.contains(type))
    {
        qWarning() << "Unknown land-use type:" << type;
        return;
    }
    if (visible == !m_hiddenTypes.contains(type))
        return;
    if (visible)
        m_hiddenTypes.remove(type);
    else
        m_hiddenTypes.insert(type);
    updateVisibleTypes();
}

void TerrainLandUseGeometry::updateVisibleTypes()
{
    qsizetype indexBytes = 0;
    for (auto it = m_typeIndices.cbegin(); it != m_typeIndices.cend(); ++it)
        if (!m_hiddenTypes.contains(it.key()))
            indexBytes += it.value().size();
    QByteArray indices;
    indices.reserve(indexBytes);
    for (auto it = m_typeIndices.cbegin(); it != m_typeIndices.cend(); ++it)
        if (!m_hiddenTypes.contains(it.key()))
            indices.append(it.value());
    if (indices.isEmpty() != (m_visibleVertexCount == 0))
        setVertexData(indices.isEmpty() ? QByteArray() : m_allVertices);
    m_visibleVertexCount = indices.size() / sizeof(quint32);
    setIndexData(indices);
    update();
    emit typeVisibilityChanged();
}

TerrainLandUseGeometry::~TerrainLandUseGeometry()
{
    if (m_cancel)
        m_cancel->store(true);
}

void TerrainLandUseGeometry::componentComplete()
{
    QQuick3DGeometry::componentComplete();
    if (m_enabled)
        invalidate();
}

void TerrainLandUseGeometry::setTerrain(TerrainGeometry* terrain)
{
    if (m_terrain == terrain)
        return;
    if (m_terrain)
        disconnect(m_terrain, nullptr, this, nullptr);
    m_terrain = terrain;
    if (m_terrain)
        connect(m_terrain, &TerrainGeometry::meshChanged, this, &TerrainLandUseGeometry::invalidate);
    emit inputsChanged();
    invalidate();
}

void TerrainLandUseGeometry::setEnabled(bool enabled)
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

void TerrainLandUseGeometry::invalidate()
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

void TerrainLandUseGeometry::startGeneration()
{
    if (!m_enabled || m_busy || !m_dirty || !m_terrain || !m_terrain->mesh())
        return;

    const auto terrain = m_terrain->sceneMeshes();
    const auto mapProperty = m_terrain->sceneMapProperty();
    m_runningRevision = m_revision;
    m_cancel = std::make_shared<std::atomic<bool>>(false);
    const auto cancelled = m_cancel;
    m_busy = true;
    emit busyChanged();
    m_watcher.setFuture(QtConcurrent::run([terrain, mapProperty, cancelled] {
        TerrainLandUseResult result;
        try
        {
            result = generateLandUse(terrain, mapProperty, cancelled.get());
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

void TerrainLandUseGeometry::reportError(const QString& message)
{
    if (m_error == message)
        return;
    m_error = message;
    qWarning().noquote() << "Unable to generate 3D land-use polygons:" << message;
    emit errorChanged();
}
