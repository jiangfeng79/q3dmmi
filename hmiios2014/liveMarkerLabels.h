#pragma once

#include <QDateTime>
#include <QString>

inline QString flightMarkerLabel(const QString& callsign, int altitudeFeet)
{
    return altitudeFeet > 0 ? callsign + '\n' + QString::number(altitudeFeet) : callsign;
}

inline QString busMarkerLabel(const QString& service, const QString& queue,
                              const QString& estimatedArrival, const QString& load, const QString& type,
                              const QDateTime& now = QDateTime::currentDateTime())
{
    const auto arrival = QDateTime::fromString(estimatedArrival, Qt::ISODate);
    const auto seconds = arrival.isValid() ? now.secsTo(arrival) : 0;
    const QString eta = arrival.isValid()
        ? QStringLiteral("%1m").arg(seconds > 0 ? seconds / 60 : 0) : QStringLiteral("Arr");
    return QStringLiteral("Svc %1 (%2)\n%3 [%4,%5]")
        .arg(service, queue, eta, load.isEmpty() ? QStringLiteral("SEA") : load,
             type.isEmpty() ? QStringLiteral("SD") : type);
}
