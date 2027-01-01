#pragma once

#include "services/logitech/logitech_device_list.h"
#include "services/logitech/logitech_service.h"

#include <QElapsedTimer>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

// The battery levels of the wireless Logitech devices
class LogitechMonitor : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(RowModel *devices READ devices CONSTANT)
    // True from refresh() until all devices have responded
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)

public:
    explicit LogitechMonitor(QObject *parent = nullptr);
    explicit LogitechMonitor(std::shared_ptr<LogitechService> service, QObject *parent = nullptr);

    LogitechDeviceList *devices() { return &m_devices; }
    bool loading() const { return m_loading; }

    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void loadingChanged();

private:
    void setLoading(bool loading);

    const std::shared_ptr<LogitechService> m_service;
    LogitechDeviceList m_devices;
    bool m_loading = false;
    QElapsedTimer m_loadingSince;
    QTimer m_loaded;
};
