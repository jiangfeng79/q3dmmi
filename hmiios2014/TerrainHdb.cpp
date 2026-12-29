#include "TerrainHdb.h"

#include <QDebug>
#include <QFile>
#include <QPromise>
#include <QtConcurrent/QtConcurrentRun>

#include <charconv>
#include <cmath>
#include <cstring>
#include <new>
#include <stdexcept>

#include "TerrainGeometry.h"
#include "geoTransform.h"

namespace
{
QPointF svy21ToWgs84(double easting, double northing)
{
    constexpr double pi = 3.14159265358979323846;
    constexpr double a = 6378137.0;
    constexpr double f = 1.0 / 298.257223563;
    constexpr double lon0 = 103.83333333333333 * pi / 180.0;
    constexpr double lat0 = 1.3666666666666667 * pi / 180.0;
    constexpr double k0 = 1.0;
    constexpr double falseEasting = 28001.642;
    constexpr double falseNorthing = 38744.572;

    const double e2 = f * (2.0 - f);
    const double ep2 = e2 / (1.0 - e2);

    const auto meridionalArc = [&](double latitude) {
        return a
               * ((1.0 - e2 / 4.0 - 3.0 * e2 * e2 / 64.0 - 5.0 * e2 * e2 * e2 / 256.0) * latitude
                  - (3.0 * e2 / 8.0 + 3.0 * e2 * e2 / 32.0 + 45.0 * e2 * e2 * e2 / 1024.0) * std::sin(2.0 * latitude)
                  + (15.0 * e2 * e2 / 256.0 + 45.0 * e2 * e2 * e2 / 1024.0) * std::sin(4.0 * latitude)
                  - (35.0 * e2 * e2 * e2 / 3072.0) * std::sin(6.0 * latitude));
    };
    const double m0 = meridionalArc(lat0);
    const double m1 = m0 + (northing - falseNorthing) / k0;
    const double mu = m1 / (a * (1.0 - e2 / 4.0 - 3.0 * e2 * e2 / 64.0 - 5.0 * e2 * e2 * e2 / 256.0));
    const double e1 = (1.0 - std::sqrt(1.0 - e2)) / (1.0 + std::sqrt(1.0 - e2));
    const double phi1 = mu + (3.0 * e1 / 2.0 - 27.0 * e1 * e1 * e1 / 32.0) * std::sin(2.0 * mu)
                        + (21.0 * e1 * e1 / 16.0 - 55.0 * e1 * e1 * e1 * e1 / 32.0) * std::sin(4.0 * mu)
                        + (151.0 * e1 * e1 * e1 / 96.0) * std::sin(6.0 * mu)
                        + (1097.0 * e1 * e1 * e1 * e1 / 512.0) * std::sin(8.0 * mu);
    const double sin1 = std::sin(phi1);
    const double cos1 = std::cos(phi1);
    const double tan1 = std::tan(phi1);
    const double n1 = a / std::sqrt(1.0 - e2 * sin1 * sin1);
    const double r1 = a * (1.0 - e2) / std::pow(1.0 - e2 * sin1 * sin1, 1.5);
    const double t1 = tan1 * tan1;
    const double c1 = ep2 * cos1 * cos1;
    const double d = (easting - falseEasting) / (k0 * n1);
    const double d2 = d * d;
    const double d3 = d2 * d;
    const double d4 = d2 * d2;
    const double d5 = d4 * d;
    const double d6 = d3 * d3;

    const double latitude =
        phi1
        - (n1 * tan1 / r1)
              * (d2 / 2.0 - (5.0 + 3.0 * t1 + 10.0 * c1 - 4.0 * c1 * c1 - 9.0 * ep2) * d4 / 24.0
                 + (61.0 + 90.0 * t1 + 298.0 * c1 + 45.0 * t1 * t1 - 252.0 * ep2 - 3.0 * c1 * c1) * d6 / 720.0);
    const double longitude =
        lon0
        + (d - (1.0 + 2.0 * t1 + c1) * d3 / 6.0
           + (5.0 - 2.0 * c1 + 28.0 * t1 - 3.0 * c1 * c1 + 8.0 * ep2 + 24.0 * t1 * t1) * d5 / 120.0)
              / cos1;
    return QPointF(longitude * 180.0 / pi, latitude * 180.0 / pi);
}

void loadHdbBuildingMeshes(QPromise<HdbBatch>& promise, const MapProperty& property,
                           const std::shared_ptr<std::atomic<bool>>& cancelled)
{
    QFile file(QStringLiteral("./hdb3d/hdb.obj"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        throw std::runtime_error("Unable to open Singapore HDB 3D data ./hdb3d/hdb.obj");

    std::vector<QVector3D> sourceVertices;
    sourceVertices.reserve(1221294);
    std::vector<TerrainVertex> vertices;
    std::vector<std::uint32_t> indices;
    constexpr size_t trianglesPerBatch = 8192;
    vertices.reserve(trianglesPerBatch * 3);
    indices.reserve(trianglesPerBatch * 3);
    bool published = false;
    const auto publish = [&] {
        if (indices.empty())
            return;
        std::vector<QVector2D> uv;
        uv.reserve(vertices.size());
        for (size_t i = 0; i < vertices.size(); ++i)
            uv.emplace_back(i % 3 == 0 ? 1.0f : 0.0f, i % 3 == 1 ? 1.0f : 0.0f);
        auto mesh = std::make_shared<const TerrainMesh>(std::move(vertices), std::move(indices), std::move(uv));
        HdbBatch batch;
        batch.mesh = mesh;
        batch.vertices.resize(static_cast<qsizetype>(mesh->vertices().size()) * 8 * sizeof(float));
        for (size_t i = 0; i < mesh->vertices().size(); ++i)
        {
            const auto& vertex = mesh->vertices()[i];
            const auto& texCoord = mesh->textureCoordinates()[i];
            const float packed[]{vertex.position.x(), vertex.position.y(), vertex.position.z(), vertex.normal.x(),
                                 vertex.normal.y(),   vertex.normal.z(),   texCoord.x(),        texCoord.y()};
            std::memcpy(batch.vertices.data() + i * sizeof(packed), packed, sizeof(packed));
        }
        batch.indices = QByteArray(reinterpret_cast<const char*>(mesh->indices().data()),
                                   static_cast<qsizetype>(mesh->indices().size()) * sizeof(std::uint32_t));
        promise.addResult(std::move(batch));
        published = true;
        vertices.clear();
        indices.clear();
        vertices.reserve(trianglesPerBatch * 3);
        indices.reserve(trianglesPerBatch * 3);
    };
    while (!file.atEnd())
    {
        if (cancelled->load())
            return;
        const QByteArray line = file.readLine();
        const char* p = line.constData();
        const char* end = p + line.size();
        const auto skipSpace = [&] {
            while (p < end && (*p == ' ' || *p == '\t'))
                ++p;
        };
        if (line.startsWith("v "))
        {
            p += 2;
            double values[3];
            for (double& value : values)
            {
                skipSpace();
                const auto parsed = std::from_chars(p, end, value);
                if (parsed.ec != std::errc())
                    throw std::runtime_error("Invalid vertex in Singapore HDB 3D data");
                p = parsed.ptr;
            }
            const double east = values[0], north = values[1], height = values[2];
            if (!std::isfinite(east) || !std::isfinite(north) || !std::isfinite(height) || height < 0)
                throw std::runtime_error("Invalid coordinate or height in Singapore HDB 3D data");
            const QPointF wgs84 = svy21ToWgs84(east, north);
            const float x = X_WGS84_BUILD_COORD_TO_MAP_COORD(wgs84.x(), property);
            const float z = -Y_WGS84_BUILD_COORD_TO_MAP_COORD(wgs84.y(), property);
            sourceVertices.emplace_back(x, static_cast<float>(height) + CoastalTerrain::BoardHeightMetres, z);
        }
        else if (line.startsWith("f "))
        {
            p += 2;
            std::vector<std::uint32_t> face;
            while (true)
            {
                skipSpace();
                if (p == end || *p == '\n' || *p == '\r' || *p == '#')
                    break;
                int oneBased = 0;
                const auto parsed = std::from_chars(p, end, oneBased);
                if (parsed.ec != std::errc() || oneBased <= 0 || static_cast<size_t>(oneBased) > sourceVertices.size())
                    throw std::runtime_error("Invalid face index in Singapore HDB 3D data");
                face.push_back(static_cast<std::uint32_t>(oneBased - 1));
                p = parsed.ptr;
                if (p < end && *p == '/')
                    while (p < end && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r')
                        ++p;
                else if (p < end && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r')
                    throw std::runtime_error("Invalid face in Singapore HDB 3D data");
            }
            if (face.size() < 3)
                throw std::runtime_error("Invalid face in Singapore HDB 3D data");
            for (size_t i = 1; i + 1 < face.size(); ++i)
            {
                const QVector3D& a = sourceVertices[face[0]];
                const QVector3D& b = sourceVertices[face[i]];
                const QVector3D& c = sourceVertices[face[i + 1]];
                const QVector3D cross = QVector3D::crossProduct(b - a, c - a);
                if (cross.lengthSquared() > 1e-10)
                {
                    const QVector3D normal = cross.normalized();
                    for (const QVector3D& point : {a, b, c})
                    {
                        indices.push_back(static_cast<std::uint32_t>(vertices.size()));
                        vertices.push_back({point, normal});
                    }
                    if (indices.size() >= trianglesPerBatch * 3)
                        publish();
                }
            }
        }
    }
    if (file.error() != QFileDevice::NoError)
        throw std::runtime_error("Unable to read Singapore HDB 3D data");
    if (!published && indices.empty())
        throw std::runtime_error("Singapore HDB 3D data contains no building mesh");
    publish();
}
}  // namespace

int HdbGeometryModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : m_geometries.size();
}

QVariant HdbGeometryModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_geometries.size() || role != Qt::UserRole + 1)
        return {};
    return QVariant::fromValue(m_geometries[index.row()]);
}

QHash<int, QByteArray> HdbGeometryModel::roleNames() const
{
    return {{Qt::UserRole + 1, "meshGeometry"}};
}

void HdbGeometryModel::append(QQuick3DGeometry* geometry)
{
    const int row = m_geometries.size();
    beginInsertRows({}, row, row);
    m_geometries.append(geometry);
    endInsertRows();
}

void HdbGeometryModel::clear()
{
    beginResetModel();
    const auto old = std::move(m_geometries);
    m_geometries.clear();
    endResetModel();
    for (auto* geometry : old)
        geometry->deleteLater();
}

TerrainHdb::TerrainHdb(TerrainGeometry* owner) : QObject(owner), m_owner(owner), m_model(this)
{
    connect(&m_watcher, &QFutureWatcher<HdbBatch>::resultReadyAt, this, [this](int index) {
        if (m_restartPending || m_cancel->load())
            return;
        const auto batch = m_watcher.resultAt(index);
        if (!batch.error.isEmpty())
        {
            qWarning().noquote() << "Unable to load HDB buildings:" << batch.error;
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
    connect(&m_watcher, &QFutureWatcher<HdbBatch>::finished, this, [this] {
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

TerrainHdb::~TerrainHdb()
{
    if (m_cancel)
        m_cancel->store(true);
}

void TerrainHdb::load(MapProperty property)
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
    m_watcher.setFuture(QtConcurrent::run([property, cancelled](QPromise<HdbBatch>& promise) {
        const auto reportFailure = [&](const std::exception& exception) {
            if (!cancelled->load())
            {
                HdbBatch failed;
                failed.error = QString::fromUtf8(exception.what());
                promise.addResult(std::move(failed));
            }
        };
        try
        {
            loadHdbBuildingMeshes(promise, property, cancelled);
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
