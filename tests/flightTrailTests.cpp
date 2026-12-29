#include <QCoreApplication>
#include <QDebug>

#include <algorithm>
#include <cmath>

#include "flightLayerParser.h"
#include "liveMarkerLabels.h"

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
        if ((count != 2 && count != 90) || std::abs(geometry.vertexOpacity[geometry.lineIndices[start]] - 0.1f) > 0.001f
            || std::abs(geometry.vertexOpacity[geometry.lineIndices[i - 1]] - 1.0f) > 0.001f)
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
    table[QStringLiteral("single")].latest.callsign = QStringLiteral("UNKNOWN");
    table[QStringLiteral("single")].latest.altBaro = -1;
    table[QStringLiteral("two")].latest.callsign = QStringLiteral("SQ123");
    table[QStringLiteral("two")].latest.altBaro = 12000;
    table[QStringLiteral("long")].latest.callsign = QStringLiteral("GROUND");
    table[QStringLiteral("long")].latest.altBaro = 0;
    markers.setTable(table);
    const auto markerGeometry = markers.parse(options);
    if (!markerGeometry.vertexOpacity.empty())
    {
        qCritical() << "Aircraft markers must not have trail opacity";
        return 6;
    }
    for (const auto& text : {"UNKNOWN", "SQ123 12000", "GROUND"})
    {
        if (!std::any_of(markerGeometry.labels.begin(), markerGeometry.labels.end(),
                         [&](const Label& label) { return label.text == text; }))
        {
            qCritical() << "Shared flight formatting must preserve 2D altitude handling" << text;
            return 7;
        }
    }
    const auto now = QDateTime::fromString(QStringLiteral("2026-01-01T12:00:00Z"), Qt::ISODate);
    if (busMarkerLabel(QStringLiteral("10"), QStringLiteral("2nd"), now.addSecs(119).toString(Qt::ISODate),
                       QStringLiteral("LSD"), QStringLiteral("DD"), now)
                .replace(QStringLiteral("\n"), QStringLiteral(": "))
            != QStringLiteral("Svc 10 (2nd): 1m [LSD,DD]")
        || busMarkerLabel(QStringLiteral("10"), QStringLiteral("Next"), now.addSecs(-1).toString(Qt::ISODate), {}, {},
                          now)
               != QStringLiteral("Svc 10 (Next)\n0m [SEA,SD]")
        || busMarkerLabel(QStringLiteral("10"), QStringLiteral("3rd"), QStringLiteral("invalid"), {}, {}, now)
               != QStringLiteral("Svc 10 (3rd)\nArr [SEA,SD]"))
    {
        qCritical() << "Shared bus formatting must preserve ETA rounding, past arrivals and defaults";
        return 8;
    }
    return 0;
}
