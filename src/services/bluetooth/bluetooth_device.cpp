#include "services/bluetooth/bluetooth_device.h"

#include <winrt/Windows.Devices.Bluetooth.h>

// Don't import the whole namespace, because it also contains a BluetoothDevice
using winrt::Windows::Devices::Bluetooth::BluetoothLEAppearanceCategories;
using winrt::Windows::Devices::Bluetooth::BluetoothLEAppearanceSubcategories;
using winrt::Windows::Devices::Bluetooth::BluetoothMajorClass;
using winrt::Windows::Devices::Bluetooth::BluetoothMinorClass;

namespace {

QString kindOfPeripheral(int minor)
{
    switch ((minor >> 4) & 0x3) {
    case 1:
        return u"keyboard"_s;
    case 2:
        return u"mouse"_s;
    }
    // Joystick, gamepad, remote control or sensing device
    const int part = minor & 0x0F;
    return part >= 2 && part <= 5 ? u"controller"_s : u"generic"_s;
}

QString kindOf(BluetoothMajorClass major, int minor)
{
    switch (major) {
    case BluetoothMajorClass::AudioVideo:
        return minor == 1 || minor == 2 ? u"headset"_s : minor == 6 || minor == 7 ? u"headphones"_s : u"speaker"_s;
    case BluetoothMajorClass::Phone:
        return u"phone"_s;
    case BluetoothMajorClass::Computer:
        return minor == int(BluetoothMinorClass::ComputerTablet)   ? u"tablet"_s
               : minor == int(BluetoothMinorClass::ComputerLaptop) ? u"laptop"_s
                                                                   : u"computer"_s;
    case BluetoothMajorClass::Peripheral:
        return kindOfPeripheral(minor);
    case BluetoothMajorClass::Wearable:
        return u"watch"_s;
    case BluetoothMajorClass::Imaging:
        return (minor & 0x08) != 0 ? u"camera"_s : u"generic"_s;
    case BluetoothMajorClass::Toy: {
        const int part = minor & 0x0F;
        return part == 1 || part == 2 || part == 5 ? u"controller"_s : u"generic"_s;
    }
    default:
        return u"generic"_s;
    }
}

} // namespace

bool BluetoothDevice::canConnect() const
{
    return !isLe && (kind == u"headphones" || kind == u"headset" || kind == u"speaker");
}

void BluetoothDevice::setClass(int major, int minor)
{
    const auto type = BluetoothMajorClass(major);
    kind = kindOf(type, minor);
    m_use = type == BluetoothMajorClass::AudioVideo   ? Use::Audio
            : type == BluetoothMajorClass::Peripheral ? Use::Input
                                                      : Use::None;
}

void BluetoothDevice::setAppearance(int category, int subcategory)
{
    using Categories = BluetoothLEAppearanceCategories;
    using Subcategories = BluetoothLEAppearanceSubcategories;
    kind = u"generic"_s;
    if (category == Categories::HumanInterfaceDevice()) {
        if (subcategory == Subcategories::Keyboard())
            kind = u"keyboard"_s;
        else if (subcategory == Subcategories::Mouse())
            kind = u"mouse"_s;
        else if (subcategory == Subcategories::Joystick() || subcategory == Subcategories::Gamepad())
            kind = u"controller"_s;
        m_use = kind != u"generic" ? Use::Input : Use::None;
    } else if (category == Categories::Phone()) {
        kind = u"phone"_s;
    } else if (category == Categories::Computer()) {
        kind = u"computer"_s;
    } else if (category == Categories::Watch()) {
        kind = u"watch"_s;
    }
}

void BluetoothDevice::setConnected(bool isConnected)
{
    connected = isConnected;
    if (!connected)
        battery = -1;
    profiles = !connected            ? QStringList()
               : m_use == Use::Audio ? QStringList{u"mic"_s, u"audio"_s}
               : m_use == Use::Input ? QStringList{u"input"_s}
                                     : QStringList();
}

QString bluetoothAddress(quint64 number)
{
    QStringList parts;
    for (int shift = 40; shift >= 0; shift -= 8)
        parts.append(u"%1"_s.arg((number >> shift) & 0xFF, 2, 16, u'0').toUpper());
    return parts.join(u':');
}
