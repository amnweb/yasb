#pragma once

#include <QMetaType>
#include <QString>
#include <QStringList>

// A Bluetooth device that is paired with this PC or was found by a scan
struct BluetoothDevice
{
    // In the format AA:BB:CC:DD:EE:FF, and as a number
    QString address;
    quint64 number = 0;
    QString name;
    // headphones, headset, speaker, phone, tablet, laptop, computer, keyboard, mouse, controller, watch, camera or
    // generic
    QString kind = u"generic"_s;
    // mic, audio and input. Only set while the device is connected.
    QStringList profiles;
    // Paired or already known to Windows
    bool known = false;
    bool connected = false;
    // Bluetooth Low Energy
    bool isLe = false;
    // In percent. -1 if the device doesn't report it or isn't connected.
    int battery = -1;

    bool operator==(const BluetoothDevice &) const = default;

    // Windows can only connect and disconnect audio devices with classic Bluetooth
    bool canConnect() const;
    // Sets the kind from the major and minor class of the device. Used for classic Bluetooth.
    void setClass(int major, int minor);
    // Sets the kind from the category and subcategory of the appearance. Used for Low Energy devices.
    void setAppearance(int category, int subcategory);
    void setConnected(bool isConnected);

private:
    enum class Use { None, Audio, Input };
    Use m_use = Use::None;
};

QString bluetoothAddress(quint64 number);
