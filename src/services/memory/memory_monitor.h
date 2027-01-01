#pragma once

#include "services/common/poller.h"

#include <QObject>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

// In bytes
struct MemoryReading
{
    quint64 total = 0;
    quint64 available = 0;
    quint64 swapTotal = 0;
    double swapPercent = 0;
    quint64 cached = 0;
};

// {virtual: {total, available, percent, used, free}, swap: {total, used, free, percent}, cached_bytes}
class MemoryMonitor : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantMap data READ data NOTIFY dataChanged)
    Q_PROPERTY(int updateInterval READ updateInterval WRITE setUpdateInterval NOTIFY updateIntervalChanged)

public:
    explicit MemoryMonitor(QObject *parent = nullptr);

    QVariantMap data() const { return m_data; }
    int updateInterval() const { return m_polling.interval(); }
    void setUpdateInterval(int interval);

Q_SIGNALS:
    void dataChanged();
    void updateIntervalChanged();

private:
    QVariantMap m_data;
    Polling<MemoryReading> m_polling;
};
