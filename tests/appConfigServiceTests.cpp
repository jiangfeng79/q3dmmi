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

    const QString outputPath = directory.filePath(QStringLiteral("saved.json"));
    if (!service.saveToFile(outputPath))
    {
        return 6;
    }

    AppConfig::Data saved;
    if (!AppConfig::load(outputPath, saved))
    {
        return 7;
    }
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
