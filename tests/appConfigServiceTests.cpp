#include "AppConfigService.h"

#include <QTemporaryDir>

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
    if (service.value(QStringLiteral("app"), QStringLiteral("language")) != QStringLiteral("zh") ||
        service.values().value(QStringLiteral("app.language")).toString() != QStringLiteral("zh"))
    {
        return 4;
    }

    if (service.setValue(QStringLiteral("app"), QStringLiteral("unknown"), QStringLiteral("value")) ||
        service.setValue(QStringLiteral("app"), QStringLiteral("fullscreen"), QStringLiteral("invalid")))
    {
        return 5;
    }

    if (!service.setValue(QStringLiteral("display"), QStringLiteral("terrainAntialiasing"), QStringLiteral("4"))
        || service.value(QStringLiteral("display"), QStringLiteral("terrainAntialiasing")) != QStringLiteral("4"))
        return 9;

    const QString outputPath = directory.filePath(QStringLiteral("saved.json"));
    if (service.value(QStringLiteral("display"), QStringLiteral("terrainAmbientOcclusion")) != QStringLiteral("true")
        || !service.setValue(QStringLiteral("display"), QStringLiteral("terrainAmbientOcclusion"), QStringLiteral("false")))
        return 12;
    if (!service.saveToFile(outputPath))
    {
        return 6;
    }

    AppConfig::Data saved;
    if (!AppConfig::load(outputPath, saved))
    {
        return 7;
    }
    if (!service.setValue(QStringLiteral("display"), QStringLiteral("terrainAntialiasing"), QStringLiteral("2"))
        || !service.loadFromFile(outputPath)
        || service.value(QStringLiteral("display"), QStringLiteral("terrainAntialiasing")) != QStringLiteral("4"))
        return 10;
    if (!service.setValue(QStringLiteral("display"), QStringLiteral("terrainAntialiasing"), QStringLiteral("3"))
        || service.value(QStringLiteral("display"), QStringLiteral("terrainAntialiasing")) != QStringLiteral("0"))
        return 11;
    if (!service.setValue(QStringLiteral("display"), QStringLiteral("terrainAmbientOcclusion"), QStringLiteral("true"))
        || !service.loadFromFile(outputPath)
        || service.value(QStringLiteral("display"), QStringLiteral("terrainAmbientOcclusion")) != QStringLiteral("false"))
        return 13;
    for (AppConfig::Field field : AppConfig::fields())
    {
        if (AppConfig::fieldGroup(field) == QStringLiteral("app") &&
            AppConfig::fieldName(field) == QStringLiteral("language") &&
            AppConfig::fieldValue(field, saved) != QStringLiteral("zh"))
        {
            return 8;
        }
    }

    return 0;
}
