#pragma once

#include "services/bluetooth/bluetooth_device.h"

#include <QList>
#include <QObject>

#include <memory>

struct BluetoothStatus
{
    bool on = false;
    // All paired and known devices
    QList<BluetoothDevice> devices;
};

// The Bluetooth service, shared by all widgets. No function blocks, and results are sent as signals. Tests use their
// own implementation.
class BluetoothService : public QObject
{
    Q_OBJECT

public:
    // Returns the shared service. It watches Bluetooth as long as it has at least one user.
    static std::shared_ptr<BluetoothService> shared();

    // The last known status
    const BluetoothStatus &status() const { return m_status; }

    // Reads the known devices again
    virtual void refresh() = 0;
    // Also searches for new devices, which takes several seconds
    virtual void scan() = 0;
    // Returns false if another change is still in progress
    virtual bool turn(bool on) = 0;
    virtual void setConnected(const QString &address, bool connected) = 0;

Q_SIGNALS:
    void statusChanged(const BluetoothStatus &status);
    // The result of a scan, including the known devices
    void scanned(const QList<BluetoothDevice> &devices);
    void failed(const QString &error);
    // The result of setConnected. error is empty on success.
    void connectionFinished(const QString &error);

protected:
    void setStatus(const BluetoothStatus &status)
    {
        m_status = status;
        emit statusChanged(status);
    }

private:
    BluetoothStatus m_status;
};
