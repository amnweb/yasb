#include "services/battery/battery_status.h"

#include "services/common/numbers.h"
#include "win/windows.h"

#include <devguid.h>
#include <setupapi.h>
#include <winioctl.h>

#include <batclass.h>

#include <memory>

namespace {

// The path of the first battery, or an empty string
std::wstring devicePath()
{
    const HDEVINFO devices = SetupDiGetClassDevsW(&GUID_DEVCLASS_BATTERY, nullptr, nullptr,
                                                  DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devices == INVALID_HANDLE_VALUE)
        return {};
    std::wstring path;
    SP_DEVICE_INTERFACE_DATA device{.cbSize = sizeof device};
    if (SetupDiEnumDeviceInterfaces(devices, nullptr, &GUID_DEVCLASS_BATTERY, 0, &device)) {
        DWORD size = 0;
        SetupDiGetDeviceInterfaceDetailW(devices, &device, nullptr, 0, &size, nullptr);
        if (size >= sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)) {
            const auto buffer = std::make_unique<std::byte[]>(size);
            auto *detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W *>(buffer.get());
            detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
            if (SetupDiGetDeviceInterfaceDetailW(devices, &device, detail, size, nullptr, nullptr))
                path = detail->DevicePath;
        }
    }
    SetupDiDestroyDeviceInfoList(devices);
    return path;
}

template<typename Question, typename Answer>
bool ask(HANDLE battery, DWORD code, Question &question, Answer &answer)
{
    DWORD returned = 0;
    return DeviceIoControl(battery, code, &question, sizeof question, &answer, sizeof answer, &returned, nullptr);
}

void askDriver(HANDLE battery, BatteryStatus &status)
{
    ULONG wait = 0;
    BATTERY_QUERY_INFORMATION query{};
    if (!ask(battery, IOCTL_BATTERY_QUERY_TAG, wait, query.BatteryTag) || query.BatteryTag == BATTERY_TAG_INVALID)
        return;

    BATTERY_INFORMATION information{};
    query.InformationLevel = BatteryInformation;
    if (ask(battery, IOCTL_BATTERY_QUERY_INFORMATION, query, information)) {
        if (information.DesignedCapacity != BATTERY_UNKNOWN_CAPACITY)
            status.designedCapacity = information.DesignedCapacity;
        if (information.FullChargedCapacity != BATTERY_UNKNOWN_CAPACITY)
            status.fullCapacity = information.FullChargedCapacity;
        if (information.CycleCount > 0)
            status.cycleCount = information.CycleCount;
        // 4 characters without a null terminator
        const auto *chemistry = reinterpret_cast<const char *>(information.Chemistry);
        status.chemistry = QString::fromLatin1(chemistry, qstrnlen(chemistry, sizeof information.Chemistry));
    }

    BATTERY_WAIT_STATUS now{.BatteryTag = query.BatteryTag, .HighCapacity = 0xFFFFFFFF};
    BATTERY_STATUS current{};
    if (ask(battery, IOCTL_BATTERY_QUERY_STATUS, now, current)) {
        status.charging = (current.PowerState & BATTERY_CHARGING) != 0;
        if (ULONG(current.Rate) != ULONG(BATTERY_UNKNOWN_RATE))
            status.rate = current.Rate / 1000.0;
        if (current.Voltage != BATTERY_UNKNOWN_VOLTAGE)
            status.voltage = current.Voltage / 1000.0;
        if (current.Capacity != BATTERY_UNKNOWN_CAPACITY)
            status.capacity = current.Capacity;
    }

    ULONG tenthsOfKelvin = 0;
    query.InformationLevel = BatteryTemperature;
    if (ask(battery, IOCTL_BATTERY_QUERY_INFORMATION, query, tenthsOfKelvin)) {
        // Some drivers return invalid values
        if (const double celsius = tenthsOfKelvin / 10.0 - 273.15; celsius >= -40 && celsius <= 100)
            status.temperature = rounded(celsius);
    }
}

} // namespace

std::optional<BatteryStatus> readBattery()
{
    SYSTEM_POWER_STATUS power;
    if (!GetSystemPowerStatus(&power) || (power.BatteryFlag & BATTERY_FLAG_NO_BATTERY) != 0
        || power.BatteryLifePercent == BATTERY_PERCENTAGE_UNKNOWN)
        return std::nullopt;
    BatteryStatus status{.charge = power.BatteryLifePercent,
                         .charging = (power.BatteryFlag & BATTERY_FLAG_CHARGING) != 0,
                         .pluggedIn = power.ACLineStatus == AC_LINE_ONLINE};
    if (power.BatteryLifeTime != BATTERY_LIFE_UNKNOWN)
        status.timeRemaining = int(power.BatteryLifeTime);

    // Cached. If the device can't be opened, for example because the battery was removed, it is looked up again.
    static std::wstring path;
    if (path.empty())
        path = devicePath();
    if (path.empty())
        return status;
    const HANDLE battery = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                       nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (battery == INVALID_HANDLE_VALUE) {
        path.clear();
        return status;
    }
    askDriver(battery, status);
    CloseHandle(battery);
    return status;
}
