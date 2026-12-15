#include <QGuiApplication>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QUrl>

int main(int argc, char* argv[])
{
    QGuiApplication application(argc, argv);
    QObject config;
    QObject buses;
    QObject flights;
    QObject map;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("appConfig"), &config);
    engine.rootContext()->setContextProperty(QStringLiteral("busInfo"), &buses);
    engine.rootContext()->setContextProperty(QStringLiteral("flightTracking"), &flights);
    engine.rootContext()->setContextProperty(QStringLiteral("mapViewModel"), &map);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));

    if (engine.rootObjects().size() != 1)
    {
        return 1;
    }

    const QObject* root = engine.rootObjects().constFirst();
    if (root->property("configuration").value<QObject*>() != &config ||
        root->property("buses").value<QObject*>() != &buses ||
        root->property("flights").value<QObject*>() != &flights ||
        root->property("map").value<QObject*>() != &map)
    {
        return 2;
    }

    return 0;
}
