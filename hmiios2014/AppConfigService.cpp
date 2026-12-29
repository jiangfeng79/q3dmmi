#include "AppConfigService.h"

#include <QDebug>

#include "landUseMask.h"

AppConfigService::AppConfigService(QObject* parent) : QObject(parent)
{
    m_observerId = m_database.addObserver([this](AppConfig::Field, const AppConfig::Data&) { emit valuesChanged(); });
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

QStringList AppConfigService::hiddenLandUseTypes() const
{
    return hiddenLandUseTypesFromMask(m_database.data().landUsageMask);
}

bool AppConfigService::setLandUseTypeVisible(const QString& type, bool visible)
{
    AppConfig::Data data = m_database.data();
    if (!setLandUseMaskBit(data.landUsageMask, type, visible))
    {
        qWarning() << "Land-use type has no filter bit:" << type;
        return false;
    }
    m_database.replace(data);
    return true;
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
