#pragma once

#include "services/common/poller.h"

#include <QObject>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

struct CpuReading
{
    // In MHz
    double frequency = 0;
    double baseFrequency = 0;
    double percent = 0;
    QList<double> percentPerCore = {0};
    int physicalCores = 1;
    int logicalCores = 1;
};

// {cores: {physical, total}, freq: {current, min, max}, percent: {total, core: []}}
class CpuMonitor : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantMap data READ data NOTIFY dataChanged)
    Q_PROPERTY(int updateInterval READ updateInterval WRITE setUpdateInterval NOTIFY updateIntervalChanged)

public:
    explicit CpuMonitor(QObject *parent = nullptr);

    QVariantMap data() const { return m_data; }
    int updateInterval() const { return m_polling.interval(); }
    void setUpdateInterval(int interval);

Q_SIGNALS:
    void dataChanged();
    void updateIntervalChanged();

private:
    QVariantMap m_data;
    Polling<CpuReading> m_polling;
};
