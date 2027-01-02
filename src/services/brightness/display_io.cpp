#include "services/brightness/display_io.h"

#include "core/background.h"
#include "win/system/power_scheme.h"
#include "win/text.h"

#include <QDebug>

#include <highlevelmonitorconfigurationapi.h>
#include <lowlevelmonitorconfigurationapi.h>
#include <physicalmonitorenumerationapi.h>
#include <powrprof.h>

#include <winrt/Windows.Devices.Display.h>
#include <winrt/Windows.Foundation.h>

#include <cmath>
#include <vector>

using namespace winrt::Windows::Devices::Display;

namespace {

// Monitors don't respond to every request
constexpr int ATTEMPTS = 5;
constexpr DWORD ATTEMPT_PAUSE = 100;

constexpr GUID VIDEO{0x7516b95f, 0xf776, 0x4464, {0x8c, 0x53, 0x06, 0x16, 0x7f, 0x40, 0xcc, 0x99}};
constexpr GUID BRIGHTNESS{0xaded5e82, 0xb909, 0x4619, {0x99, 0x49, 0xf5, 0xd7, 0x1d, 0xac, 0x0b, 0xcb}};

// The physical monitors of an HMONITOR. There are several if they show the same picture.
class PhysicalMonitors
{
public:
    explicit PhysicalMonitors(HMONITOR monitor)
    {
        DWORD count = 0;
        if (!GetNumberOfPhysicalMonitorsFromHMONITOR(monitor, &count) || count == 0)
            return;
        m_monitors.resize(count);
        if (!GetPhysicalMonitorsFromHMONITOR(monitor, count, m_monitors.data()))
            m_monitors.clear();
    }
    ~PhysicalMonitors()
    {
        if (!m_monitors.empty())
            DestroyPhysicalMonitors(DWORD(m_monitors.size()), m_monitors.data());
    }
    Q_DISABLE_COPY_MOVE(PhysicalMonitors)

    const std::vector<PHYSICAL_MONITOR> &all() const { return m_monitors; }

private:
    std::vector<PHYSICAL_MONITOR> m_monitors;
};

template<typename Ask>
bool untilAnswered(Ask ask)
{
    for (int attempt = 0; attempt < ATTEMPTS; ++attempt) {
        if (attempt > 0)
            Sleep(ATTEMPT_PAUSE);
        if (ask())
            return true;
    }
    return false;
}

struct Range
{
    DWORD current = 0;
    DWORD maximum = 0;
};

std::optional<Range> readRange(HANDLE monitor, display::Control control)
{
    Range range;
    if (!untilAnswered([&] {
            return GetVCPFeatureAndVCPFeatureReply(monitor, BYTE(control), nullptr, &range.current, &range.maximum);
        }))
        return std::nullopt;
    return range;
}

QString connectorName(DisplayMonitorPhysicalConnectorKind kind)
{
    switch (kind) {
    case DisplayMonitorPhysicalConnectorKind::HD15:
        return u"VGA"_s;
    case DisplayMonitorPhysicalConnectorKind::AnalogTV:
        return u"Analog TV"_s;
    case DisplayMonitorPhysicalConnectorKind::Dvi:
        return u"DVI"_s;
    case DisplayMonitorPhysicalConnectorKind::Hdmi:
        return u"HDMI"_s;
    case DisplayMonitorPhysicalConnectorKind::Lvds:
        return u"LVDS"_s;
    case DisplayMonitorPhysicalConnectorKind::Sdi:
        return u"SDI"_s;
    case DisplayMonitorPhysicalConnectorKind::DisplayPort:
        return u"DisplayPort"_s;
    default:
        return u"Unknown"_s;
    }
}

display::Description describeInterface(const wchar_t *path)
{
    try {
        const DisplayMonitor monitor = DisplayMonitor::FromInterfaceIdAsync(path).get();
        if (monitor == nullptr)
            return {};
        return {win::text(monitor.DisplayName()).trimmed(), connectorName(monitor.PhysicalConnector()),
                monitor.ConnectionKind() == DisplayMonitorConnectionKind::Internal};
    } catch (...) {
        background::caught(u"Could not look up a display"_s);
        return {};
    }
}

} // namespace

display::Description display::describe(HMONITOR monitor, const QString &device)
{
    // Prefer the internal display, otherwise use the first active one
    Description result;
    bool found = false;
    DISPLAY_DEVICEW info{.cb = sizeof info};
    for (DWORD index = 0; EnumDisplayDevicesW(win::wide(device), index, &info, EDD_GET_DEVICE_INTERFACE_NAME);
         ++index) {
        const bool active = (info.StateFlags & DISPLAY_DEVICE_ACTIVE) != 0;
        if (info.DeviceID[0] == 0 || (!active && index > 0))
            continue;
        const Description description = describeInterface(info.DeviceID);
        if (!found || (active && description.internal))
            result = description;
        found = found || active;
        if (result.internal)
            break;
    }
    if (result.name.isEmpty() && result.internal)
        result.name = u"Built-in display"_s;
    if (result.name.isEmpty()) {
        const PhysicalMonitors physical(monitor);
        if (!physical.all().empty()) {
            // The struct is packed, so copy the text before using it
            wchar_t text[PHYSICAL_MONITOR_DESCRIPTION_SIZE];
            memcpy(text, physical.all().front().szPhysicalMonitorDescription, sizeof text);
            result.name = QString::fromWCharArray(text).trimmed();
        }
    }
    return result;
}

std::optional<int> display::read(HMONITOR monitor, Control control)
{
    const PhysicalMonitors monitors(monitor);
    for (const PHYSICAL_MONITOR &physical : monitors.all()) {
        if (const auto range = readRange(physical.hPhysicalMonitor, control))
            return int(std::lround(double(range->current) / std::max<DWORD>(range->maximum, 1) * 100));
    }
    return std::nullopt;
}

void display::write(HMONITOR monitor, Control control, int percent)
{
    const PhysicalMonitors monitors(monitor);
    for (const PHYSICAL_MONITOR &physical : monitors.all()) {
        const auto range = readRange(physical.hPhysicalMonitor, control);
        const DWORD maximum = range && range->maximum > 0 ? range->maximum : 100;
        const DWORD value = std::min(maximum, DWORD(std::lround(percent * double(maximum) / 100)));
        untilAnswered([&] { return SetVCPFeature(physical.hPhysicalMonitor, BYTE(control), value); });
    }
}

std::optional<int> display::readPanel()
{
    SYSTEM_POWER_STATUS power;
    if (!GetSystemPowerStatus(&power) || power.ACLineStatus == AC_LINE_UNKNOWN)
        return std::nullopt;
    const auto value = win::power::setting(VIDEO, BRIGHTNESS, power.ACLineStatus == AC_LINE_OFFLINE);
    return value ? std::optional(int(std::min<DWORD>(*value, 100))) : std::nullopt;
}

void display::writePanel(int percent)
{
    const GUID scheme = win::power::activeScheme();
    DWORD result = PowerWriteACValueIndex(nullptr, &scheme, &VIDEO, &BRIGHTNESS, DWORD(percent));
    if (result == ERROR_SUCCESS)
        result = PowerWriteDCValueIndex(nullptr, &scheme, &VIDEO, &BRIGHTNESS, DWORD(percent));
    if (result == ERROR_SUCCESS)
        result = PowerSetActiveScheme(nullptr, &scheme);
    if (result != ERROR_SUCCESS)
        qWarning().noquote() << "Could not set the brightness of the built-in display:" << win::errorText(result);
}
