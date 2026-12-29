#include "TerrainBuildings.h"

#include <QDebug>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPromise>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <new>
#include <stdexcept>

#include "TerrainGeometry.h"
#include "geoTransform.h"
#include "polygonTessellator.h"

namespace
{
constexpr size_t TrianglesPerBatch = 65536;

// Collects extruded buildings and publishes them as render-ready batches.
class BuildingBatcher
{
public:
    explicit BuildingBatcher(QPromise<BuildingBatch>& promise) : m_promise(promise) {}

    // Ring points are map coordinates with y pointing north; the first ring is the outline, the rest are holes.
    void add(std::vector<Vertex> points, const std::vector<PolygonRingRange>& rings, float base, float top)
    {
        for (const auto& ring : rings)
            for (int i = ring.start; i < ring.end; ++i)
                addWall(points[i], points[i + 1 < ring.end ? i + 1 : ring.start], base, top);
        addRoof(points, rings, top);
        if (m_indices.size() >= TrianglesPerBatch * 3)
            publish();
    }

    void publish()
    {
        if (m_indices.empty())
            return;
        BuildingBatch batch;
        batch.vertices.resize(static_cast<qsizetype>(m_vertices.size()) * 8 * sizeof(float));
        for (size_t i = 0; i < m_vertices.size(); ++i)
        {
            const auto& vertex = m_vertices[i];
            const float packed[]{vertex.position.x(), vertex.position.y(), vertex.position.z(), vertex.normal.x(),
                                 vertex.normal.y(),   vertex.normal.z(),   m_uv[i].x(),         m_uv[i].y()};
            std::memcpy(batch.vertices.data() + i * sizeof(packed), packed, sizeof(packed));
        }
        batch.indices = QByteArray(reinterpret_cast<const char*>(m_indices.data()),
                                   static_cast<qsizetype>(m_indices.size()) * sizeof(std::uint32_t));
        batch.mesh = std::make_shared<const TerrainMesh>(std::move(m_vertices), std::move(m_indices));
        m_promise.addResult(std::move(batch));
        m_published = true;
        m_vertices.clear();
        m_indices.clear();
        m_uv.clear();
    }

    bool isEmpty() const { return !m_published && m_indices.empty(); }

private:
    std::uint32_t addVertex(const QVector3D& position, const QVector3D& normal, const QVector2D& uv)
    {
        m_vertices.push_back({position, normal});
        m_uv.push_back(uv);
        return static_cast<std::uint32_t>(m_vertices.size() - 1);
    }

    // Wall UVs run from 0 to 1 along and up each facade so the shader can outline it.
    void addWall(const Vertex& a, const Vertex& b, float base, float top)
    {
        const QVector3D normal = QVector3D(b.y - a.y, 0, b.x - a.x).normalized();
        const auto first = addVertex({a.x, base, -a.y}, normal, {0, 0});
        addVertex({b.x, base, -b.y}, normal, {1, 0});
        addVertex({b.x, top, -b.y}, normal, {1, 1});
        addVertex({a.x, top, -a.y}, normal, {0, 1});
        m_indices.insert(m_indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
    }

    void addRoof(const std::vector<Vertex>& points, const std::vector<PolygonRingRange>& rings, float top)
    {
        const auto triangles = triangulatePolygonRings(points, rings);
        std::map<std::pair<float, float>, std::uint32_t> shared;
        const auto index = [&](const Vertex& point) {
            const auto [entry, inserted] = shared.try_emplace({point.x, point.y}, 0);
            if (inserted)
                entry->second = addVertex({point.x, top, -point.y}, {0, 1, 0}, {0.5f, 0.5f});
            return entry->second;
        };
        for (size_t i = 0; i + 2 < triangles.size(); i += 3)
        {
            const Vertex& a = triangles[i];
            const Vertex& b = triangles[i + 1];
            const Vertex& c = triangles[i + 2];
            const double area = (double(b.x) - a.x) * (double(c.y) - a.y) - (double(b.y) - a.y) * (double(c.x) - a.x);
            if (area == 0)
                continue;
            const auto first = index(a);
            const auto second = index(area > 0 ? b : c);
            const auto third = index(area > 0 ? c : b);
            m_indices.insert(m_indices.end(), {first, second, third});
        }
    }

    QPromise<BuildingBatch>& m_promise;
    std::vector<TerrainVertex> m_vertices;
    std::vector<std::uint32_t> m_indices;
    std::vector<QVector2D> m_uv;
    bool m_published = false;
};

double number(const QJsonValue& value)
{
    if (!value.isDouble() || !std::isfinite(value.toDouble()))
        throw std::runtime_error("Invalid number in building data");
    return value.toDouble();
}

void addPolygon(BuildingBatcher& batcher, const QJsonArray& polygon, const MapProperty& property, float base, float top)
{
    std::vector<Vertex> points;
    std::vector<PolygonRingRange> rings;
    for (qsizetype ringIndex = 0; ringIndex < polygon.size(); ++ringIndex)
    {
        const int start = static_cast<int>(points.size());
        const auto samePoint = [](const Vertex& a, const Vertex& b) { return a.x == b.x && a.y == b.y; };
        for (const auto& value : polygon[ringIndex].toArray())
        {
            const QJsonArray position = value.toArray();
            const Vertex point{X_WGS84_BUILD_COORD_TO_MAP_COORD(number(position.at(0)), property),
                               Y_WGS84_BUILD_COORD_TO_MAP_COORD(number(position.at(1)), property), 0};
            if (static_cast<int>(points.size()) == start || !samePoint(points.back(), point))
                points.push_back(point);
        }
        while (static_cast<int>(points.size()) - start > 1 && samePoint(points.back(), points[start]))
            points.pop_back();

        double area = 0;
        for (int i = start + 1; i + 1 < static_cast<int>(points.size()); ++i)
            area += (double(points[i].x) - points[start].x) * (double(points[i + 1].y) - points[start].y)
                    - (double(points[i + 1].x) - points[start].x) * (double(points[i].y) - points[start].y);
        if (area == 0)
        {
            points.resize(start);
            if (ringIndex == 0)
                return;
            continue;
        }
        // Counter-clockwise outlines and clockwise holes make every wall normal face out of the building.
        if ((area > 0) != (ringIndex == 0))
            std::reverse(points.begin() + start + 1, points.end());
        rings.push_back({start, static_cast<int>(points.size())});
    }
    if (!rings.empty())
        batcher.add(std::move(points), rings, base, top);
}

void loadBuildingMeshes(QPromise<BuildingBatch>& promise, const MapProperty& property,
                        const std::shared_ptr<std::atomic<bool>>& cancelled)
{
    QFile file(QStringLiteral("./buildings3d/buildings.geojson"));
    if (!file.open(QIODevice::ReadOnly))
        throw std::runtime_error("Unable to open 3D building data ./buildings3d/buildings.geojson");
    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError)
        throw std::runtime_error("Unable to parse building data: " + parseError.errorString().toStdString());

    BuildingBatcher batcher(promise);
    for (const auto& value : document.object().value(QStringLiteral("features")).toArray())
    {
        if (cancelled->load())
            return;
        const QJsonObject feature = value.toObject();
        const QJsonObject properties = feature.value(QStringLiteral("properties")).toObject();
        // Outlines marked hide_3d are replaced by separate building parts.
        if (properties.value(QStringLiteral("hide_3d")).toBool())
            continue;
        const float base = static_cast<float>(properties.value(QStringLiteral("render_min_height")).toDouble())
                           + CoastalTerrain::BoardHeightMetres;
        const float top = static_cast<float>(number(properties.value(QStringLiteral("render_height"))))
                          + CoastalTerrain::BoardHeightMetres;
        if (!(top > base))
            continue;
        const QJsonObject geometry = feature.value(QStringLiteral("geometry")).toObject();
        const QString type = geometry.value(QStringLiteral("type")).toString();
        const QJsonArray coordinates = geometry.value(QStringLiteral("coordinates")).toArray();
        if (type == QStringLiteral("Polygon"))
            addPolygon(batcher, coordinates, property, base, top);
        else if (type == QStringLiteral("MultiPolygon"))
            for (const auto& polygon : coordinates)
                addPolygon(batcher, polygon.toArray(), property, base, top);
    }
    if (batcher.isEmpty())
        throw std::runtime_error("Building data contains no building mesh");
    batcher.publish();
}
}  // namespace

int TerrainGeometryModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : m_geometries.size();
}

QVariant TerrainGeometryModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_geometries.size() || role != Qt::UserRole + 1)
        return {};
    return QVariant::fromValue(m_geometries[index.row()]);
}

QHash<int, QByteArray> TerrainGeometryModel::roleNames() const
{
    return {{Qt::UserRole + 1, "meshGeometry"}};
}

void TerrainGeometryModel::append(QQuick3DGeometry* geometry)
{
    const int row = m_geometries.size();
    beginInsertRows({}, row, row);
    m_geometries.append(geometry);
    endInsertRows();
}

void TerrainGeometryModel::clear()
{
    beginResetModel();
    const auto old = std::move(m_geometries);
    m_geometries.clear();
    endResetModel();
    for (auto* geometry : old)
        geometry->deleteLater();
}

TerrainBuildings::TerrainBuildings(TerrainGeometry* owner) : QObject(owner), m_owner(owner), m_model(this)
{
    connect(&m_watcher, &QFutureWatcher<BuildingBatch>::resultReadyAt, this, [this](int index) {
        if (m_restartPending || m_cancel->load())
            return;
        const auto batch = m_watcher.resultAt(index);
        if (!batch.error.isEmpty())
        {
            qWarning().noquote() << "Unable to load buildings:" << batch.error;
            emit error(batch.error);
            return;
        }
        auto* geometry = new QQuick3DGeometry(m_owner);
        geometry->setStride(8 * sizeof(float));
        geometry->setPrimitiveType(QQuick3DGeometry::PrimitiveType::Triangles);
        geometry->addAttribute(QQuick3DGeometry::Attribute::PositionSemantic, 0, QQuick3DGeometry::Attribute::F32Type);
        geometry->addAttribute(QQuick3DGeometry::Attribute::NormalSemantic, 3 * sizeof(float),
                               QQuick3DGeometry::Attribute::F32Type);
        geometry->addAttribute(QQuick3DGeometry::Attribute::TexCoordSemantic, 6 * sizeof(float),
                               QQuick3DGeometry::Attribute::F32Type);
        geometry->addAttribute(QQuick3DGeometry::Attribute::IndexSemantic, 0, QQuick3DGeometry::Attribute::U32Type);
        geometry->setVertexData(batch.vertices);
        geometry->setIndexData(batch.indices);
        geometry->setBounds(batch.mesh->boundsMinimum(), batch.mesh->boundsMaximum());
        geometry->update();
        m_meshes.push_back(batch.mesh);
        m_model.append(geometry);
        emit meshAdded();
    });
    connect(&m_watcher, &QFutureWatcher<BuildingBatch>::finished, this, [this] {
        m_loading = false;
        emit loadingChanged();
        if (m_restartPending)
        {
            m_restartPending = false;
            m_started = false;
            load(m_requestedProperty);
        }
    });
    m_watcher.setPendingResultsLimit(2);
}

TerrainBuildings::~TerrainBuildings()
{
    if (m_cancel)
        m_cancel->store(true);
}

void TerrainBuildings::load(MapProperty property)
{
    m_requestedProperty = property;
    const bool sameTransform = m_started && property.centerX == m_mapProperty.centerX
                               && property.centerY == m_mapProperty.centerY
                               && property.mapBuildScale == m_mapProperty.mapBuildScale;
    if (sameTransform && !m_restartPending)
        return;
    if (m_loading)
    {
        m_restartPending = true;
        m_cancel->store(true);
        m_model.clear();
        m_meshes.clear();
        emit meshesCleared();
        return;
    }
    m_model.clear();
    m_meshes.clear();
    emit meshesCleared();
    m_mapProperty = property;
    m_started = true;
    m_loading = true;
    m_cancel = std::make_shared<std::atomic<bool>>(false);
    const auto cancelled = m_cancel;
    emit loadingChanged();
    m_watcher.setFuture(QtConcurrent::run([property, cancelled](QPromise<BuildingBatch>& promise) {
        const auto reportFailure = [&](const std::exception& exception) {
            if (!cancelled->load())
            {
                BuildingBatch failed;
                failed.error = QString::fromUtf8(exception.what());
                promise.addResult(std::move(failed));
            }
        };
        try
        {
            loadBuildingMeshes(promise, property, cancelled);
        }
        catch (const std::runtime_error& exception)
        {
            reportFailure(exception);
        }
        catch (const std::invalid_argument& exception)
        {
            reportFailure(exception);
        }
        catch (const std::out_of_range& exception)
        {
            reportFailure(exception);
        }
        catch (const std::length_error& exception)
        {
            reportFailure(exception);
        }
        catch (const std::bad_alloc& exception)
        {
            reportFailure(exception);
        }
    }));
}
