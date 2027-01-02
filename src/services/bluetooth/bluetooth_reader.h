#pragma once

#include "services/bluetooth/bluetooth_device.h"
#include "services/bluetooth/watched_devices.h"

#include <QList>

// Reads the Bluetooth devices from the data Windows already has. It never opens a device, because Windows sometimes
// hangs if several devices are opened at the same time, even by different programs.
class BluetoothReader
{
public:
    // changed is called on threads of Windows when read() would return new data
    explicit BluetoothReader(const std::function<void()> &changed);

    // False for a short time after the start
    bool isReady() const { return m_lowEnergy.listed() && m_classic.listed(); }
    // Returns the known devices. With an inquiry, it also returns devices nearby, which takes several seconds.
    QList<BluetoothDevice> read(bool inquiry) const;

    // Can be called from any thread
    static bool isConnected(quint64 device);

private:
    void readLowEnergy(QList<BluetoothDevice> &devices) const;

    // Only used as a notification for changes, because classic devices can be listed without it
    WatchedDevices m_classic;
    WatchedDevices m_lowEnergy;
};
