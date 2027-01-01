#pragma once

#include "services/common/poller.h"
#include "services/gpu/gpu_sensors.h"

#include <QObject>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

struct GpuReading
{
    int index = 0;
    QString name;
    // In percent
    double utilization = 0;
    // In bytes
    quint64 memoryTotal = 0;
    quint64 memoryUsed = 0;
    quint64 sharedTotal = 0;
    quint64 sharedUsed = 0;
    GpuSensors sensors;
};

// {index, name, utilization, mem_total, mem_used, mem_free, mem_shared_total, mem_shared_used, temp, fan_speed,
// power_draw} for the GPU with gpuIndex. The order is the one from Windows.
class GpuMonitor : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantMap data READ data NOTIFY dataChanged)
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    Q_PROPERTY(int gpuIndex READ gpuIndex WRITE setGpuIndex NOTIFY gpuIndexChanged)
    Q_PROPERTY(int updateInterval READ updateInterval WRITE setUpdateInterval NOTIFY updateIntervalChanged)

public:
    explicit GpuMonitor(QObject *parent = nullptr);
    ~GpuMonitor() override;

    QVariantMap data() const { return m_data; }
    bool available() const { return m_available; }
    int gpuIndex() const { return m_gpuIndex; }
    void setGpuIndex(int index);
    int updateInterval() const { return m_polling.interval(); }
    void setUpdateInterval(int interval);

Q_SIGNALS:
    void dataChanged();
    void availableChanged();
    void gpuIndexChanged();
    void updateIntervalChanged();

private:
    void watch();
    void show(const QList<GpuReading> &gpus);

    int m_gpuIndex = 0;
    bool m_available = false;
    QVariantMap m_data;
    Polling<QList<GpuReading>> m_polling;
};
