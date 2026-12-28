#include "AppConfigService.h"

#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>

AppConfigService::AppConfigService(QObject* parent) : QObject(parent)
{
    m_observerId = m_database.addObserver([this](AppConfig::Field, const AppConfig::Data&) {
        emit valuesChanged();
    });
}

AppConfigService::~AppConfigService()
{
    m_database.removeObserver(m_observerId);
}

QVariantMap AppConfigService::values() const
{
    QVariantMap result;
    for (AppConfig::Field field : AppConfig::fields())
    {
        const QString key = AppConfig::fieldGroup(field) + QLatin1Char('.') + AppConfig::fieldName(field);
        result.insert(key, AppConfig::fieldValue(field, m_database.data()));
    }
    return result;
}

bool AppConfigService::loadFromFile(const QString& path)
{
    return m_database.load(path);
}

bool AppConfigService::saveToFile(const QString& path) const
{
    return m_database.save(path);
}

bool AppConfigService::load()
{
    return loadFromFile(AppConfig::configPath());
}

bool AppConfigService::save() const
{
    return saveToFile(AppConfig::configPath());
}

QString AppConfigService::value(const QString& group, const QString& name) const
{
    for (AppConfig::Field field : AppConfig::fields())
    {
        if (AppConfig::fieldGroup(field) == group && AppConfig::fieldName(field) == name)
        {
            return AppConfig::fieldValue(field, m_database.data());
        }
    }
    return {};
}

bool AppConfigService::setValue(const QString& group, const QString& name, const QString& value)
{
    if (group == QStringLiteral("display") && name == QStringLiteral("landUsageHiddenTypes"))
    {
        QJsonParseError error{};
        const QJsonDocument document = QJsonDocument::fromJson(value.toUtf8(), &error);
        if (error.error != QJsonParseError::NoError || !document.isArray())
        {
            qWarning() << "Land-use filter must be a JSON array of type names";
            return false;
        }
        for (const QJsonValue& type : document.array())
        {
            if (!type.isString() || type.toString().trimmed().isEmpty())
            {
                qWarning() << "Land-use filter contains an invalid type name";
                return false;
            }
        }
    }
    for (AppConfig::Field field : AppConfig::fields())
    {
        if (AppConfig::fieldGroup(field) == group && AppConfig::fieldName(field) == name)
        {
            AppConfig::Data data = m_database.data();
            if (!AppConfig::setFieldValue(data, field, value))
            {
                return false;
            }
            m_database.replace(data);
            return true;
        }
    }
    return false;
}
