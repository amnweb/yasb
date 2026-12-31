#include "services/bluetooth/device_list.h"

#include <tuple>

DeviceList::DeviceList(QObject *parent)
    : RowList({{"address", &BluetoothDevice::address},
               {"name", &BluetoothDevice::name},
               {"kind", &BluetoothDevice::kind},
               {"connected", &BluetoothDevice::connected},
               {"known", &BluetoothDevice::known},
               {"battery", &BluetoothDevice::battery},
               {"profiles", &BluetoothDevice::profiles},
               {"canConnect", &BluetoothDevice::canConnect}},
              parent)
{
}

void DeviceList::update(QList<BluetoothDevice> devices)
{
    std::ranges::stable_sort(devices, {}, [](const BluetoothDevice &device) {
        return std::tuple(!device.connected, device.name.toLower());
    });
    if (replaceRows(devices))
        emit countChanged();
}

bool DeviceList::contains(const QString &address) const
{
    return std::ranges::find(rows(), address, &BluetoothDevice::address) != rows().end();
}
