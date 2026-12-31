#include "services/bluetooth/bluetooth_reader.h"

#include "services/bluetooth/bluetooth_battery.h"
#include "win/handle.h"
#include "win/text.h"

#include <bluetoothapis.h>
#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>

using winrt::Windows::Devices::Enumeration::DeviceInformation;
using winrt::Windows::Devices::Enumeration::DeviceInformationKind;

namespace {

// In units of 1.28 seconds
constexpr UCHAR INQUIRY_TIME = 2;

// Whether the device is connected
constexpr auto CONNECTED = L"System.Devices.Aep.IsConnected";
// False for devices that are paired with an adapter that isn't plugged in
constexpr auto PRESENT = L"System.Devices.Aep.IsPresent";
constexpr auto ADDRESS = L"System.Devices.Aep.DeviceAddress";
constexpr auto CATEGORY = L"System.Devices.Aep.Bluetooth.Le.Appearance.Category";
constexpr auto SUBCATEGORY = L"System.Devices.Aep.Bluetooth.Le.Appearance.Subcategory";

// Returns a property of the device, or the default value if Windows doesn't have it
template<typename Value>
Value property(const DeviceInformation &device, const wchar_t *name)
{
    return winrt::unbox_value_or<Value>(device.Properties().TryLookup(name), Value{});
}

// Returns the classic devices known to an adapter. With an inquiry, it also searches for new ones.
QList<BluetoothDevice> devicesOf(HANDLE radio, bool inquiry)
{
    BLUETOOTH_DEVICE_SEARCH_PARAMS search{.dwSize = sizeof(search),
                                          .fReturnAuthenticated = TRUE,
                                          .fReturnRemembered = TRUE,
                                          .fReturnUnknown = inquiry,
                                          .fReturnConnected = TRUE,
                                          .fIssueInquiry = inquiry,
                                          .cTimeoutMultiplier = INQUIRY_TIME,
                                          .hRadio = radio};
    BLUETOOTH_DEVICE_INFO info{.dwSize = sizeof(info)};
    const HBLUETOOTH_DEVICE_FIND finder = BluetoothFindFirstDevice(&search, &info);
    if (finder == nullptr)
        return {};
    QList<BluetoothDevice> devices;
    do {
        BluetoothDevice device;
        device.number = info.Address.ullLong;
        device.address = bluetoothAddress(device.number);
        device.name = info.szName[0] != 0 ? QString::fromWCharArray(info.szName) : device.address;
        device.known = info.fAuthenticated || info.fRemembered;
        device.setClass(int(GET_COD_MAJOR(info.ulClassofDevice)), int(GET_COD_MINOR(info.ulClassofDevice)));
        device.setConnected(info.fConnected);
        devices.append(device);
    } while (BluetoothFindNextDevice(finder, &info));
    BluetoothFindDeviceClose(finder);
    return devices;
}

QList<BluetoothDevice> classicDevices(bool inquiry)
{
    QList<BluetoothDevice> devices;
    const BLUETOOTH_FIND_RADIO_PARAMS params{sizeof(params)};
    HANDLE radio = nullptr;
    const HBLUETOOTH_RADIO_FIND finder = BluetoothFindFirstRadio(&params, &radio);
    if (finder == nullptr)
        return {};
    do {
        const win::Handle closing(radio);
        for (const BluetoothDevice &device : devicesOf(radio, inquiry)) {
            const auto other = std::ranges::find(devices, device.number, &BluetoothDevice::number);
            if (other == devices.end())
                devices.append(device);
            // The same device can be found by two adapters
            else if (std::tuple(device.known, device.connected) > std::tuple(other->known, other->connected))
                *other = device;
        }
    } while (BluetoothFindNextRadio(finder, &radio));
    BluetoothFindRadioClose(finder);
    return devices;
}

} // namespace

BluetoothReader::BluetoothReader(const std::function<void()> &changed)
    : m_classic(winrt::Windows::Devices::Bluetooth::BluetoothDevice::GetDeviceSelectorFromPairingState(true),
                {CONNECTED}, DeviceInformationKind::AssociationEndpoint, changed)
    , m_lowEnergy(winrt::Windows::Devices::Bluetooth::BluetoothLEDevice::GetDeviceSelectorFromPairingState(true),
                  {CONNECTED, PRESENT, ADDRESS, CATEGORY, SUBCATEGORY}, DeviceInformationKind::AssociationEndpoint,
                  changed)
{
}

// Adds all paired Low Energy devices
void BluetoothReader::readLowEnergy(QList<BluetoothDevice> &devices) const
{
    m_lowEnergy.forEach([&](const DeviceInformation &information) {
        if (!property<bool>(information, PRESENT))
            return;
        BluetoothDevice device;
        device.isLe = true;
        device.known = true;
        device.address = win::text(property<winrt::hstring>(information, ADDRESS)).toUpper();
        device.number = QString(device.address).remove(u':').toULongLong(nullptr, 16);
        // Devices that support both are listed as classic devices
        if (device.number == 0 || std::ranges::find(devices, device.number, &BluetoothDevice::number) != devices.end())
            return;
        device.name = win::text(information.Name()).trimmed();
        if (device.name.isEmpty())
            device.name = device.address;
        device.setAppearance(property<uint16_t>(information, CATEGORY), property<uint16_t>(information, SUBCATEGORY));
        device.setConnected(property<bool>(information, CONNECTED));
        devices.append(device);
    });
}

QList<BluetoothDevice> BluetoothReader::read(bool inquiry) const
{
    QList<BluetoothDevice> devices = classicDevices(false);
    devices.removeIf([](const BluetoothDevice &device) { return !device.known; });
    if (inquiry) {
        for (const BluetoothDevice &device : classicDevices(true)) {
            if (!device.known && std::ranges::find(devices, device.number, &BluetoothDevice::number) == devices.end())
                devices.append(device);
        }
    }
    readLowEnergy(devices);
    for (BluetoothDevice &device : devices) {
        if (device.connected)
            device.battery = bluetoothBattery(device.number);
    }
    return devices;
}

bool BluetoothReader::isConnected(quint64 device)
{
    const QList<BluetoothDevice> devices = classicDevices(false);
    const auto found = std::ranges::find(devices, device, &BluetoothDevice::number);
    return found != devices.end() && found->connected;
}
