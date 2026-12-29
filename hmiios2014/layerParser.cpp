#include "layerParser.h"

#include <QDebug>

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <math.h>
#include <set>

#include "geoTransform.h"

namespace
{
// Returns the trimmed value of the field for every record, or nothing if it cannot be read.
std::vector<std::string> readFieldValues(const QString& fileName, const QString& field)
{
    std::vector<std::string> values;
    DBFHandle table = DBFOpen(fileName.toStdString().c_str(), "rb");
    const int fieldIndex = table ? DBFGetFieldIndex(table, field.toStdString().c_str()) : -1;
    if (fieldIndex >= 0)
    {
        for (int record = 0; record < DBFGetRecordCount(table); ++record)
        {
            const char* value = DBFReadStringAttribute(table, record, fieldIndex);
            values.push_back(value ? QString::fromUtf8(value).trimmed().toStdString() : std::string());
        }
    }
    else
    {
        qWarning() << "Unable to read category field" << field << "from" << fileName;
    }
    if (table)
        DBFClose(table);
    return values;
}
}  // namespace

// ---------------------------------------------------------------------------
// ShapefileLayerParser
// ---------------------------------------------------------------------------
ShapefileLayerParser::ShapefileLayerParser(const QString& a_fileName, const QString& a_layerName,
                                           const QString& a_categoryField)
    : m_fileName(a_fileName), m_layerName(a_layerName), m_categoryField(a_categoryField)
{
}

ShapefileLayerParser::~ShapefileLayerParser()
{
    freeMemory();
}

void ShapefileLayerParser::freeMemory()
{
    m_shapeFileReader.freeMemory();
    m_dbfFileReader.freeMemory();
}

LayerGeometry ShapefileLayerParser::parse(const Options& a_options)
{
    return parseImpl(a_options, false);
}

LayerGeometry ShapefileLayerParser::parseImpl(const Options& a_options, bool deriveBaseProperty)
{
    LayerGeometry geo;
    geo.property = a_options.baseProperty;

    // Serialize access to the raw readers' buffers. The render thread may call
    // freeMemory() (e.g. when vsync is toggled and GPU resources are released)
    // while this worker thread is parsing, so hold both readers' locks for the
    // whole read -> consume -> release span to keep `entity` from being freed
    // or reallocated mid-parse.
    std::lock_guard<std::recursive_mutex> dbfLock(m_dbfFileReader.mutex());
    std::lock_guard<std::recursive_mutex> shapeLock(m_shapeFileReader.mutex());


    // Read the raw source layer (shapefile + dbf).
    const QString l_qsShpFileName = m_fileName + QString(".shp");
    const QString l_qsDbfFileName = m_fileName + QString(".dbf");
    if (m_layerName.isEmpty())
    {
        m_dbfFileReader.read(l_qsDbfFileName.toStdString().c_str());
        m_shapeFileReader.read(l_qsShpFileName.toStdString().c_str());
    }
    else
    {
        m_dbfFileReader.readLayer(l_qsDbfFileName.toStdString().c_str(), m_layerName.toStdString().c_str());
        m_shapeFileReader.readLayer(l_qsShpFileName.toStdString().c_str(), m_dbfFileReader);
    }

    ShpReader::ShpEntity* l_shapeEntity = m_shapeFileReader.getEntity();
    DBFReader::DBFEntity* l_dbfEntity = m_dbfFileReader.getEntity();

    if (deriveBaseProperty)
    {
        geo.property.centerX = 103.84810f;
        geo.property.centerY = static_cast<float>(WGS84_TO_WGS84WEBMERCATOR(1.35059));
        geo.property.width = static_cast<float>(m_shapeFileReader.getShpMaxX() - m_shapeFileReader.getShpMinX());
        geo.property.height = static_cast<float>(m_shapeFileReader.getShpMaxY() - m_shapeFileReader.getShpMinY());
        geo.property.scale = 0.02f;
        geo.property.totalNumberOfVertex = 0;
    }

    std::vector<std::string> recordCategories;
    if (!m_categoryField.isEmpty())
    {
        recordCategories = readFieldValues(l_qsDbfFileName, m_categoryField);
        std::set<std::string> names(recordCategories.begin(), recordCategories.end());
        names.erase(std::string());
        geo.categories.assign(names.begin(), names.end());
    }
    const auto categoryOf = [&geo, &recordCategories](int record) {
        if (record >= static_cast<int>(recordCategories.size()))
            return -1;
        const auto found = std::lower_bound(geo.categories.begin(), geo.categories.end(), recordCategories[record]);
        return found != geo.categories.end() && *found == recordCategories[record]
                   ? static_cast<int>(found - geo.categories.begin())
                   : -1;
    };

    geo.rings.push_back(0);
    int l_iTotalVertex = 0;
    if (l_shapeEntity)
    {
        for (int n = 0; n < m_shapeFileReader.getNumberOfEntity(); ++n)
            geo.property.totalNumberOfVertex += l_shapeEntity[n].totalVertex;

        geo.vertices.resize(geo.property.totalNumberOfVertex);
        geo.lineIndices.reserve(geo.property.totalNumberOfVertex + geo.rings.size());

        for (int n = 0; n < m_shapeFileReader.getNumberOfEntity(); ++n)
        {
            // Compute the text label position for this entity (WGS84 space).
            if (l_dbfEntity && l_dbfEntity[n].stringValue != NULL)
            {
                double lon, lat;
                float angle = 0.0f;
                if (a_options.useWgs84BuildTransform)
                {
                    lon = ((l_shapeEntity[n].maxX + l_shapeEntity[n].minX) / 2);
                    lat = ((l_shapeEntity[n].maxY + l_shapeEntity[n].minY) / 2);
                }
                else
                {
                    lon = ((l_shapeEntity[n].maxX + l_shapeEntity[n].minX) / 2) / geo.property.mapBuildScale;
                    lat = WGS84WEBMERCATOR_TO_WGS84(((l_shapeEntity[n].maxY + l_shapeEntity[n].minY) / 2)
                                                    / geo.property.mapBuildScale);
                }
                if (l_shapeEntity[n].type == SHPT_ARC)
                {
                    std::srand(std::time(0));
                    int random_variable = std::rand() % (l_shapeEntity[n].totalVertex);
                    if (random_variable == (l_shapeEntity[n].totalVertex - 1))
                        random_variable--;

                    lon = (l_shapeEntity[n].coordinate[random_variable][0]
                           + l_shapeEntity[n].coordinate[random_variable + 1][0])
                          / 2 / geo.property.mapBuildScale;
                    lat = WGS84WEBMERCATOR_TO_WGS84((l_shapeEntity[n].coordinate[random_variable][1]
                                                     + l_shapeEntity[n].coordinate[random_variable + 1][1])
                                                    / 2 / geo.property.mapBuildScale);
                    angle = (float)(atan2(-l_shapeEntity[n].coordinate[random_variable + 1][1]
                                              + l_shapeEntity[n].coordinate[random_variable][1],
                                          l_shapeEntity[n].coordinate[random_variable + 1][0]
                                              - l_shapeEntity[n].coordinate[random_variable][0])
                                    / M_PI * 180.0);
                }

                Label label;
                label.longitude = lon;
                label.latitude = lat;
                label.angle = angle;
                label.followsMapRotation = l_shapeEntity[n].type == SHPT_ARC;
                label.text = l_dbfEntity[n].stringValue;
                label.category = categoryOf(n);
                geo.labels.push_back(label);
            }

            // Transform the shape vertices into map space.
            l_iTotalVertex += l_shapeEntity[n].totalVertex;
            for (int i = 0; i < l_shapeEntity[n].totalVertex; ++i)
            {
                const int idx = l_iTotalVertex - l_shapeEntity[n].totalVertex + i;
                Vertex v;
                if (a_options.useWgs84BuildTransform)
                {
                    v.x = X_WGS84_BUILD_COORD_TO_MAP_COORD(l_shapeEntity[n].coordinate[i][0], geo.property);
                    v.y = Y_WGS84_BUILD_COORD_TO_MAP_COORD(l_shapeEntity[n].coordinate[i][1], geo.property);
                }
                else
                {
                    v.x = X_METRE_COORD_TO_MAP_COORD(l_shapeEntity[n].coordinate[i][0], geo.property);
                    v.y = Y_METRE_COORD_TO_MAP_COORD(l_shapeEntity[n].coordinate[i][1], geo.property);
                }
                v.z = (float)a_options.layerDepth;
                geo.vertices[idx] = v;
                if (l_shapeEntity[n].isRing[i] == 1 && i > 0)
                    geo.lineIndices.push_back(0xFFFFFFFF);  // break the strip between parts
                geo.lineIndices.push_back(static_cast<unsigned int>(idx));

                if (l_shapeEntity[n].isRing[i] == 1)
                {
                    geo.rings.push_back(idx);
                    geo.renderType.push_back(l_shapeEntity[n].type);
                    if (!geo.categories.empty())
                        geo.ringCategory.push_back(categoryOf(n));
                }
            }
            geo.rings.push_back(l_iTotalVertex);
            geo.renderType.push_back(l_shapeEntity[n].type);
            if (!geo.categories.empty())
                geo.ringCategory.push_back(categoryOf(n));
            geo.lineIndices.push_back(0xFFFFFFFF);  // Primitive Restart Index
        }
    }

    // The raw file data has been fully consumed into renderable geometry, so
    // release it now.
    freeMemory();

    return geo;
}

LayerGeometry ShapefileLayerParser::parseBase()
{
    Options options;
    return parseImpl(options, true);
}
