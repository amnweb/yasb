#pragma once

#include <winrt/Windows.Devices.Radios.h>

#include <functional>
#include <optional>

namespace win {

// The switch for Wi-Fi or Bluetooth from the quick settings of Windows. All functions block, so don't use them on the
// GUI thread.
class Radio
{
public:
    using Kind = winrt::Windows::Devices::Radios::RadioKind;

    // Returns nothing if there is no adapter
    static std::optional<bool> isOn(Kind kind);
    // Returns false if there is no adapter or Windows doesn't allow it. Windows may ask the user for permission the
    // first time.
    static bool turn(Kind kind, bool on);

    // changed is called on threads of Windows
    Radio(Kind kind, std::function<void(bool on)> changed);
    ~Radio();
    Q_DISABLE_COPY_MOVE(Radio)

    // Starts watching and returns whether the switch is on, or nothing if there is no adapter. Does nothing if it is
    // already being watched.
    std::optional<bool> watch();
    void stopWatching();

private:
    Kind m_kind;
    std::function<void(bool)> m_changed;
    winrt::Windows::Devices::Radios::Radio m_radio{nullptr};
    winrt::event_token m_token;
};

} // namespace win
