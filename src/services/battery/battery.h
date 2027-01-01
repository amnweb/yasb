#pragma once

#include "services/battery/battery_status.h"

#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

// {percent, charging, pluggedIn, timeRemaining, timeUnlimited, timeUnknown, timeText, timeNatural, rate, voltage,
// capacity, fullCapacity, designedCapacity, temperature, cycleCount, health, chemistry}. All values after timeNatural
// are null if the battery doesn't report them.
class BatteryMonitor : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool available READ available NOTIFY dataChanged)
    Q_PROPERTY(QVariantMap data READ data NOTIFY dataChanged)
    Q_PROPERTY(int updateInterval READ updateInterval WRITE setUpdateInterval NOTIFY updateIntervalChanged)

public:
    explicit BatteryMonitor(QObject *parent = nullptr);

    bool available() const { return m_available; }
    QVariantMap data() const { return m_data; }
    int updateInterval() const { return m_timer.interval(); }
    void setUpdateInterval(int interval);

    Q_INVOKABLE void refresh();

    static QVariantMap toMap(const BatteryStatus &status);
    // Formats a duration in words, for example "2 hours"
    static QString inWords(int seconds);

Q_SIGNALS:
    void dataChanged();
    void updateIntervalChanged();

private:
    bool m_available = false;
    QVariantMap m_data;
    QTimer m_timer;
};
