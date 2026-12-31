#include "services/bluetooth/bluetooth_battery.h"

#include "win/windows.h"

#include <QStringList>

#include <cfgmgr32.h>

namespace {

// Undocumented property with the battery level that is shown in the Windows settings
constexpr DEVPROPKEY BATTERY_LEVEL{{0x104ea319, 0x6ee2, 0x4701, {0xbd, 0x47, 0x8d, 0xdb, 0xf4, 0x25, 0xbb, 0xe5}}, 2};

QStringList presentDevices(const wchar_t *enumerator)
{
    constexpr ULONG FLAGS = CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT;
    // Try again if a device was added between the two calls
    for (int attempt = 0; attempt < 2; ++attempt) {
        ULONG size = 0;
        if (CM_Get_Device_ID_List_SizeW(&size, enumerator, FLAGS) != CR_SUCCESS || size <= 1)
            return {};
        QString text(size, u'\0');
        const CONFIGRET result = CM_Get_Device_ID_ListW(enumerator, reinterpret_cast<wchar_t *>(text.data()), size,
                                                        FLAGS);
        if (result == CR_SUCCESS)
            return text.split(u'\0', Qt::SkipEmptyParts);
        if (result != CR_BUFFER_SMALL)
            return {};
    }
    return {};
}

int batteryOf(const QString &id)
{
    DEVINST device = 0;
    if (CM_Locate_DevNodeW(&device, const_cast<wchar_t *>(win::wide(id)), CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS)
        return -1;
    DEVPROPTYPE type = 0;
    BYTE level = 0;
    ULONG size = sizeof(level);
    if (CM_Get_DevNode_PropertyW(device, &BATTERY_LEVEL, &type, &level, &size, 0) != CR_SUCCESS
        || type != DEVPROP_TYPE_BYTE || level > 100)
        return -1;
    return level;
}

} // namespace

int bluetoothBattery(quint64 address)
{
    const QString hex = u"%1"_s.arg(address, 12, 16, u'0');
    // The hands-free service of a headset has the most reliable value. If it has none yet, the others only have an
    // outdated one.
    for (const wchar_t *enumerator : {L"BthHFEnum", L"BTHENUM", L"BTHLE"}) {
        const QStringList ids = presentDevices(enumerator).filter(hex, Qt::CaseInsensitive);
        for (const QString &id : ids) {
            if (const int level = batteryOf(id); level >= 0)
                return level;
        }
        if (!ids.isEmpty() && enumerator == std::wstring_view(L"BthHFEnum"))
            return -1;
    }
    return -1;
}
