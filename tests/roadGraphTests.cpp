#include "roadGraph.h"

#include <QCoreApplication>
#include <QDebug>
#include <QTemporaryDir>

#include <shapefil.h>

static bool createRoad(const QString& path, double endX)
{
    const QByteArray name = path.toLocal8Bit();
    SHPHandle file = SHPCreate(name.constData(), SHPT_ARC);
    if (!file)
    {
        return false;
    }

    const double x[] = {0.0, endX};
    const double y[] = {0.0, 0.0};
    SHPObject* road = SHPCreateSimpleObject(SHPT_ARC, 2, x, y, nullptr);
    const bool written = road && SHPWriteObject(file, -1, road) >= 0;
    if (road)
    {
        SHPDestroyObject(road);
    }
    SHPClose(file);
    return written;
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    if (!dir.isValid())
    {
        qCritical() << "Unable to create temporary road data";
        return 1;
    }

    const QString missing = dir.filePath(QStringLiteral("missing"));
    const QString degenerate = dir.filePath(QStringLiteral("degenerate"));
    const QString valid = dir.filePath(QStringLiteral("valid"));
    if (!createRoad(degenerate, 0.0) || !createRoad(valid, 100.0))
    {
        qCritical() << "Unable to create road data";
        return 2;
    }

    RoadGraph graph;
    if (graph.build(missing, missing, missing) || graph.isValid() ||
        graph.build(degenerate, missing, missing) || graph.isValid())
    {
        qCritical() << "Graph without edges should be invalid";
        return 3;
    }
    if (!graph.build(valid, missing, missing) || !graph.isValid())
    {
        qCritical() << "Graph with a road edge should be valid";
        return 4;
    }

    const int start = graph.nearestNode(0.0, 0.0);
    const int end = graph.nearestNode(100.0, 0.0);
    const RoadGraph::Polyline route = graph.routeBetween(start, end);
    if (route.size() != 2 || route.front() != QPointF(0.0, 0.0) || route.back() != QPointF(100.0, 0.0))
    {
        qCritical() << "Route does not follow the road edge";
        return 5;
    }
    std::atomic<bool> cancelled{true};
    if (!graph.routeBetween(start, end, &cancelled).empty())
    {
        qCritical() << "Cancelled routing must stop without publishing a path";
        return 7;
    }
    if (graph.build(missing, missing, missing) || graph.isValid())
    {
        qCritical() << "Rebuilding without edges should invalidate the graph";
        return 6;
    }
    return 0;
}
