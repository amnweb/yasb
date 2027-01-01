#pragma once

#include <QObject>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

// The time in other cities, and the list of cities added by the user
class TimeZones : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // [{name, zone}]
    Q_PROPERTY(QVariantList cities READ cities NOTIFY changed)
    // Empty for local time
    Q_PROPERTY(QString shownCity READ shownCity NOTIFY changed)

public:
    explicit TimeZones(QObject *parent = nullptr);

    QVariantList cities() const;
    QString shownCity() const;

    // Formats the time in an IANA time zone. An empty name, "local" and unknown names use the local time.
    Q_INVOKABLE QString format(const QString &zone, const QString &pattern, const QString &locale);
    // The difference to the local time in minutes
    Q_INVOKABLE int minutesAhead(const QString &zone);
    Q_INVOKABLE QVariantList findCities(const QString &text);
    Q_INVOKABLE void addCity(const QString &name);
    Q_INVOKABLE void removeCity(const QString &name);
    Q_INVOKABLE void showCity(const QString &name);

Q_SIGNALS:
    void changed();
};
