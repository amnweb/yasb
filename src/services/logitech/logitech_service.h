#pragma once

#include "services/logitech/logitech_devices.h"

#include <QObject>

#include <memory>

// The wireless Logitech devices, shared by all widgets. No function blocks. Tests use their own implementation.
class LogitechService : public QObject
{
    Q_OBJECT

public:
    // Returns the shared service. It watches the devices as long as it has at least one user.
    static std::shared_ptr<LogitechService> shared();

    // The last known devices
    const QList<LogitechDevice> &devices() const { return m_devices; }
    // Reads the battery level of all devices and emits a signal when it has finished
    virtual void refresh() = 0;

Q_SIGNALS:
    void devicesChanged(const QList<LogitechDevice> &devices);
    void refreshed();

protected:
    void setDevices(const QList<LogitechDevice> &devices)
    {
        m_devices = devices;
        emit devicesChanged(devices);
    }

private:
    QList<LogitechDevice> m_devices;
};
