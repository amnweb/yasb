#pragma once

#include <winrt/Windows.Devices.Enumeration.h>

#include <functional>
#include <memory>
#include <vector>

// A list of the devices that match a selector, updated by a DeviceWatcher. Windows provides all properties, so the
// devices don't have to be opened.
class WatchedDevices
{
public:
    using Information = winrt::Windows::Devices::Enumeration::DeviceInformation;

    // changed is called on threads of Windows: when all devices have been listed, and then for every added, removed or
    // changed device
    WatchedDevices(const winrt::hstring &selector, const std::vector<winrt::hstring> &properties,
                   winrt::Windows::Devices::Enumeration::DeviceInformationKind kind, std::function<void()> changed);
    ~WatchedDevices();
    Q_DISABLE_COPY_MOVE(WatchedDevices)

    // Whether Windows has finished listing the existing devices
    bool listed() const;
    void forEach(const std::function<void(const Information &)> &read) const;

private:
    struct State;
    using Watcher = winrt::Windows::Devices::Enumeration::DeviceWatcher;

    // Shared with the handlers, because Windows can still call them for a short time after they were removed
    std::shared_ptr<State> m_state;
    Watcher m_watcher;
    Watcher::Added_revoker m_added;
    Watcher::Updated_revoker m_updated;
    Watcher::Removed_revoker m_removed;
    Watcher::EnumerationCompleted_revoker m_completed;
    Watcher::Stopped_revoker m_stopped;
};
