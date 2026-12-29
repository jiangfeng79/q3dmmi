#include <QFile>
#include <QTemporaryDir>

#include "AppConfigService.h"

int main()
{
    QTemporaryDir directory;
    if (!directory.isValid())
    {
        return 1;
    }

    AppConfigService service;
    if (!service.loadFromFile(QStringLiteral(APP_CONFIG_SCHEMA_PATH)))
    {
        return 2;
    }

    if (!service.setValue(QStringLiteral("app"), QStringLiteral("language"), QStringLiteral("zh")))
    {
        return 3;
    }
    if (service.value(QStringLiteral("app"), QStringLiteral("language")) != QStringLiteral("zh")
        || service.values().value(QStringLiteral("app.language")).toString() != QStringLiteral("zh"))
    {
        return 4;
    }

    if (service.setValue(QStringLiteral("app"), QStringLiteral("unknown"), QStringLiteral("value"))
        || service.setValue(QStringLiteral("app"), QStringLiteral("fullscreen"), QStringLiteral("invalid")))
    {
        return 5;
    }

    if (!service.setValue(QStringLiteral("display"), QStringLiteral("terrainAntialiasing"), QStringLiteral("4"))
        || service.value(QStringLiteral("display"), QStringLiteral("terrainAntialiasing")) != QStringLiteral("4"))
        return 9;
    const auto mask = [&] { return service.value(QStringLiteral("display"), QStringLiteral("landUsageMask")); };
    if (mask() != QStringLiteral("0xffffffffffffffff") || !service.hiddenLandUseTypes().isEmpty()
        || !service.setLandUseTypeVisible(QStringLiteral("residential"), false)
        || !service.setLandUseTypeVisible(QStringLiteral("forest"), false)
        || !service.setLandUseTypeVisible(QStringLiteral("park"), false)
        || !service.setLandUseTypeVisible(QStringLiteral("park"), true))
        return 25;
    const QString landUsageMask = mask();
    const QStringList hiddenTypes{QStringLiteral("forest"), QStringLiteral("residential")};
    if (service.hiddenLandUseTypes() != hiddenTypes
        || service.setLandUseTypeVisible(QStringLiteral("unknown type"), false)
        || service.setValue(QStringLiteral("display"), QStringLiteral("landUsageMask"), QStringLiteral("forest"))
        || mask() != landUsageMask)
        return 26;

    const QString outputPath = directory.filePath(QStringLiteral("saved.json"));
    const QVariantMap terrainCamera{
        {QStringLiteral("panX"), QStringLiteral("1250.25")},        {QStringLiteral("panY"), QStringLiteral("12.5")},
        {QStringLiteral("panZ"), QStringLiteral("-840.75")},        {QStringLiteral("yaw"), QStringLiteral("123.5")},
        {QStringLiteral("pitch"), QStringLiteral("27.25")},         {QStringLiteral("roll"), QStringLiteral("-15.5")},
        {QStringLiteral("zoomScale"), QStringLiteral("0.0000125")},
    };
    for (auto field = terrainCamera.cbegin(); field != terrainCamera.cend(); ++field)
        if (!service.setValue(QStringLiteral("terrainCamera"), field.key(), field.value().toString()))
            return 18;
    if (service.value(QStringLiteral("display"), QStringLiteral("terrainAmbientOcclusion")) != QStringLiteral("true")
        || !service.setValue(QStringLiteral("display"), QStringLiteral("terrainAmbientOcclusion"),
                             QStringLiteral("false")))
        return 12;
    if (service.value(QStringLiteral("display"), QStringLiteral("terrainWaves")) != QStringLiteral("true")
        || !service.setValue(QStringLiteral("display"), QStringLiteral("terrainWaves"), QStringLiteral("false")))
        return 14;
    if (!service.saveToFile(outputPath))
    {
        return 6;
    }
    AppConfigService restartedService;
    if (!restartedService.loadFromFile(outputPath))
        return 19;
    if (restartedService.value(QStringLiteral("display"), QStringLiteral("landUsageMask")) != landUsageMask
        || restartedService.hiddenLandUseTypes() != hiddenTypes)
        return 27;
    for (auto field = terrainCamera.cbegin(); field != terrainCamera.cend(); ++field)
        if (restartedService.value(QStringLiteral("terrainCamera"), field.key()).toDouble()
            != field.value().toString().toDouble())
            return 20;
    if (!restartedService.setValue(QStringLiteral("terrainCamera"), QStringLiteral("zoomScale"), QStringLiteral("-1"))
        || restartedService.value(QStringLiteral("terrainCamera"), QStringLiteral("zoomScale")).toDouble() != 1)
        return 21;

    AppConfig::Data saved;
    if (!AppConfig::load(outputPath, saved))
    {
        return 7;
    }
    if (!service.setValue(QStringLiteral("display"), QStringLiteral("terrainAntialiasing"), QStringLiteral("2"))
        || !service.loadFromFile(outputPath)
        || service.value(QStringLiteral("display"), QStringLiteral("terrainAntialiasing")) != QStringLiteral("4"))
        return 10;
    const QString fxaaPath = directory.filePath(QStringLiteral("fxaa.json"));
    if (!service.setValue(QStringLiteral("display"), QStringLiteral("terrainAntialiasing"), QStringLiteral("1"))
        || !service.saveToFile(fxaaPath))
        return 23;
    AppConfigService fxaaService;
    if (!fxaaService.loadFromFile(fxaaPath)
        || fxaaService.value(QStringLiteral("display"), QStringLiteral("terrainAntialiasing")) != QStringLiteral("1"))
        return 24;
    if (!service.setValue(QStringLiteral("display"), QStringLiteral("terrainAntialiasing"), QStringLiteral("3"))
        || service.value(QStringLiteral("display"), QStringLiteral("terrainAntialiasing")) != QStringLiteral("0"))
        return 11;
    if (!service.setValue(QStringLiteral("display"), QStringLiteral("terrainAmbientOcclusion"), QStringLiteral("true"))
        || !service.loadFromFile(outputPath)
        || service.value(QStringLiteral("display"), QStringLiteral("terrainAmbientOcclusion"))
               != QStringLiteral("false"))
        return 13;
    if (service.value(QStringLiteral("display"), QStringLiteral("terrainWaves")) != QStringLiteral("false"))
        return 15;
    QFile legacy(directory.filePath(QStringLiteral("legacy.json")));
    if (!legacy.open(QIODevice::WriteOnly) || legacy.write("{\"display\":{}}") < 0)
        return 16;
    legacy.close();
    AppConfigService legacyService;
    if (!legacyService.loadFromFile(legacy.fileName())
        || legacyService.value(QStringLiteral("display"), QStringLiteral("terrainWaves")) != QStringLiteral("true")
        || !legacyService.hiddenLandUseTypes().isEmpty())
        return 17;
    if (legacyService.value(QStringLiteral("terrainCamera"), QStringLiteral("zoomScale")).toDouble() != 1
        || legacyService.value(QStringLiteral("terrainCamera"), QStringLiteral("pitch")).toDouble() != 40
        || legacyService.value(QStringLiteral("terrainCamera"), QStringLiteral("yaw")).toDouble() != 35)
        return 22;
    for (AppConfig::Field field : AppConfig::fields())
    {
        if (AppConfig::fieldGroup(field) == QStringLiteral("app")
            && AppConfig::fieldName(field) == QStringLiteral("language")
            && AppConfig::fieldValue(field, saved) != QStringLiteral("zh"))
        {
            return 8;
        }
    }

    return 0;
}
