#include "services/energy_saver/energy_saver.h"

#include "core/background.h"
#include "win/events/wnf.h"
#include "win/system/power_scheme.h"

namespace {

constexpr GUID ENERGY_SAVER{0xde830923, 0xa562, 0x41af, {0xa0, 0x86, 0xe3, 0xa2, 0xc6, 0xba, 0xd2, 0xda}};
constexpr GUID BATTERY_THRESHOLD{0xe69653ca, 0xcf7f, 0x4f05, {0xaa, 0x73, 0xcb, 0x83, 0x3f, 0xa9, 0x0a, 0xd4}};

bool isOn()
{
    // Windows 11 24H2 has a new state, and the old one can stay off
    if (const auto state = win::wnf::read(win::wnf::ENERGY_SAVER_STATE_V2))
        return *state != 0;
    return (win::wnf::read(win::wnf::ENERGY_SAVER_STATE).value_or(0) & 0x2) != 0;
}

} // namespace

EnergySaver::EnergySaver(QObject *parent)
    : QObject(parent)
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &EnergySaver::read);
    read();
}

void EnergySaver::read()
{
    m_timer.start(1000);
    const bool active = isOn();
    if (active != m_active) {
        m_active = active;
        emit activeChanged();
    }
}

EnergySaver::Override EnergySaver::overrideFor(bool active, bool onBattery, int charge, int threshold)
{
    const bool automatic = onBattery && charge <= threshold;
    if (active == automatic)
        return Override::Automatic;
    return active ? Override::On : Override::Off;
}

void EnergySaver::setActive(bool active)
{
    SYSTEM_POWER_STATUS power;
    if (!GetSystemPowerStatus(&power))
        return;
    try {
        const DWORD threshold = win::power::setting(ENERGY_SAVER, BATTERY_THRESHOLD, true).value_or(0);
        const Override wanted = overrideFor(active, power.ACLineStatus != AC_LINE_ONLINE, power.BatteryLifePercent,
                                            int(threshold));
        win::wnf::publish(win::wnf::ENERGY_SAVER_OVERRIDE, quint32(wanted));
    } catch (...) {
        background::caught(u"Could not change energy saver"_s);
    }
    // Windows needs a moment to apply the change
    m_timer.start(500);
}
