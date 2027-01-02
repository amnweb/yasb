#include "win/network/radio.h"

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>

using namespace winrt::Windows::Devices::Radios;
using WindowsRadio = winrt::Windows::Devices::Radios::Radio;

namespace {

WindowsRadio find(RadioKind kind)
{
    for (const WindowsRadio &radio : WindowsRadio::GetRadiosAsync().get()) {
        if (radio.Kind() == kind)
            return radio;
    }
    return nullptr;
}

} // namespace

std::optional<bool> win::Radio::isOn(Kind kind)
{
    std::optional<bool> on;
    for (const WindowsRadio &radio : WindowsRadio::GetRadiosAsync().get()) {
        if (radio.Kind() == kind)
            on = on.value_or(false) || radio.State() == RadioState::On;
    }
    return on;
}

bool win::Radio::turn(Kind kind, bool on)
{
    if (WindowsRadio::RequestAccessAsync().get() != RadioAccessStatus::Allowed)
        return false;
    const WindowsRadio radio = find(kind);
    return radio != nullptr
           && radio.SetStateAsync(on ? RadioState::On : RadioState::Off).get() == RadioAccessStatus::Allowed;
}

win::Radio::Radio(Kind kind, std::function<void(bool)> changed)
    : m_kind(kind)
    , m_changed(std::move(changed))
{
}

win::Radio::~Radio()
{
    stopWatching();
}

std::optional<bool> win::Radio::watch()
{
    if (m_radio == nullptr) {
        m_radio = find(m_kind);
        if (m_radio == nullptr)
            return std::nullopt;
        // Copy the callback, because Windows can still call it for a short time after it was removed
        m_token = m_radio.StateChanged([changed = m_changed](const WindowsRadio &radio, const auto &) {
            try {
                changed(radio.State() == RadioState::On);
            } catch (const winrt::hresult_error &) {
                // The adapter was disconnected
            }
        });
    }
    return m_radio.State() == RadioState::On;
}

void win::Radio::stopWatching()
{
    if (const WindowsRadio radio = std::exchange(m_radio, nullptr)) {
        try {
            radio.StateChanged(m_token);
        } catch (const winrt::hresult_error &) {
        }
    }
}
