#ifndef APPCONFIGSERVICE_H
#define APPCONFIGSERVICE_H

#include <QObject>
#include <QVariantMap>

#include "appConfig.h"

class AppConfigService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap values READ values NOTIFY valuesChanged)
    Q_PROPERTY(QStringList hiddenLandUseTypes READ hiddenLandUseTypes NOTIFY valuesChanged)

public:
    explicit AppConfigService(QObject* parent = nullptr);
    ~AppConfigService() override;

    const AppConfig::Data& data() const { return m_database.data(); }
    AppConfig::Database& database() { return m_database; }
    QVariantMap values() const;
    QStringList hiddenLandUseTypes() const;

    bool loadFromFile(const QString& path);
    bool saveToFile(const QString& path) const;

public slots:
    bool load();
    bool save() const;
    QString value(const QString& group, const QString& name) const;
    bool setValue(const QString& group, const QString& name, const QString& value);
    bool setLandUseTypeVisible(const QString& type, bool visible);

signals:
    void valuesChanged();

private:
    AppConfig::Database m_database;
    AppConfig::Database::ObserverId m_observerId = 0;
};

#endif  // APPCONFIGSERVICE_H
