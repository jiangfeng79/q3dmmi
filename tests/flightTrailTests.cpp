#include "flightLayerParser.h"

#include <QCoreApplication>
#include <QDebug>

#include <cmath>

static TrackedAircraft aircraftWithSamples(int count)
{
    TrackedAircraft aircraft;
    for (int i = 0; i < count; ++i)
    {
        aircraft.history.append({1.0, 100.0 + i * 0.001, {}});
    }
    return aircraft;
}

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    FlightLayerParser parser(FlightLayerParser::Trails);
    LayerParser::Options options;

    QHash<QString, TrackedAircraft> table;
    table.insert(QStringLiteral("single"), aircraftWithSamples(1));
    parser.setTable(table);
    LayerGeometry geometry = parser.parse(options);
    if (!geometry.vertices.empty() || !geometry.vertexOpacity.empty())
    {
        qCritical() << "A single position must not produce a trail";
        return 1;
    }

    table.insert(QStringLiteral("two"), aircraftWithSamples(2));
    table.insert(QStringLiteral("long"), aircraftWithSamples(95));
    parser.setTable(table);
    geometry = parser.parse(options);
    if (geometry.vertices.size() != 92 || geometry.vertexOpacity.size() != geometry.vertices.size())
    {
        qCritical() << "Unexpected flight trail vertex or opacity count";
        return 2;
    }

    int trailCount = 0;
    size_t start = 0;
    for (size_t i = 0; i < geometry.lineIndices.size(); ++i)
    {
        if (geometry.lineIndices[i] != 0xFFFFFFFF)
            continue;
        const size_t count = i - start;
        ++trailCount;
        if ((count != 2 && count != 90) ||
            std::abs(geometry.vertexOpacity[geometry.lineIndices[start]] - 0.1f) > 0.001f ||
            std::abs(geometry.vertexOpacity[geometry.lineIndices[i - 1]] - 1.0f) > 0.001f)
        {
            qCritical() << "Trail opacity endpoints or history limit are incorrect";
            return 4;
        }
        for (size_t j = start + 1; j < i; ++j)
        {
            if (geometry.vertexOpacity[geometry.lineIndices[j]] <= geometry.vertexOpacity[geometry.lineIndices[j - 1]])
            {
                qCritical() << "Trail opacity must increase toward the aircraft";
                return 5;
            }
        }
        start = i + 1;
    }
    if (trailCount != 2 || start != geometry.lineIndices.size())
    {
        qCritical() << "Expected two independent trails";
        return 3;
    }

    FlightLayerParser markers(FlightLayerParser::Markers);
    markers.setTable(table);
    if (!markers.parse(options).vertexOpacity.empty())
    {
        qCritical() << "Aircraft markers must not have trail opacity";
        return 6;
    }
    return 0;
}
