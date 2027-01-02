#pragma once

#include "services/common/poller.h"
#include "services/disk/disk_sensors.h"

#include <QObject>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

struct DriveReading
{
    QChar letter;
    QString name;
    bool removable = false;
    // In bytes
    quint64 total = 0;
    quint64 free = 0;
    // In bytes per second
    double read = 0;
    double write = 0;
    // The disk that contains the drive
    QString model;
    QString type;
    disk::Sensors sensors;
};

// [{letter, name, removable, total, used, free, percent, read, write, model, type, temperature, temperature_limit,
// health, written, power_on}]. Values are -1 if the disk doesn't report them.
class DiskMonitor : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantList drives READ drives NOTIFY drivesChanged)
    Q_PROPERTY(int updateInterval READ updateInterval WRITE setUpdateInterval NOTIFY updateIntervalChanged)

public:
    explicit DiskMonitor(QObject *parent = nullptr);

    QVariantList drives() const { return m_drives; }
    int updateInterval() const { return m_polling.interval(); }
    void setUpdateInterval(int interval);

Q_SIGNALS:
    void drivesChanged();
    void updateIntervalChanged();

private:
    QVariantList m_drives;
    Polling<QList<DriveReading>> m_polling;
};
