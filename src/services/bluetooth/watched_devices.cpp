#include "services/bluetooth/watched_devices.h"

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>

#include <map>
#include <mutex>

using namespace winrt::Windows::Devices::Enumeration;

struct WatchedDevices::State
{
    explicit State(std::function<void()> changed)
        : changed(std::move(changed))
    {
    }

    void change(const std::function<void()> &apply)
    {
        {
            const std::scoped_lock lock(mutex);
            apply();
            if (!listed)
                return;
        }
        changed();
    }

    const std::function<void()> changed;
    std::mutex mutex;
    std::map<winrt::hstring, DeviceInformation> devices;
    bool listed = false;
};

WatchedDevices::WatchedDevices(const winrt::hstring &selector, const std::vector<winrt::hstring> &properties,
                               DeviceInformationKind kind, std::function<void()> changed)
    : m_state(std::make_shared<State>(std::move(changed)))
    , m_watcher(DeviceInformation::CreateWatcher(selector, properties, kind))
{
    const auto listed = [state = m_state](const auto &, const auto &) { state->change([&] { state->listed = true; }); };
    m_added = m_watcher.Added(winrt::auto_revoke, [state = m_state](const auto &, const DeviceInformation &device) {
        state->change([&] { state->devices.insert_or_assign(device.Id(), device); });
    });
    m_updated = m_watcher.Updated(
        winrt::auto_revoke, [state = m_state](const auto &, const DeviceInformationUpdate &update) {
            state->change([&] {
                if (const auto device = state->devices.find(update.Id()); device != state->devices.end())
                    device->second.Update(update);
            });
        });
    m_removed = m_watcher.Removed(winrt::auto_revoke,
                                  [state = m_state](const auto &, const DeviceInformationUpdate &update) {
                                      state->change([&] { state->devices.erase(update.Id()); });
                                  });
    m_completed = m_watcher.EnumerationCompleted(winrt::auto_revoke, listed);
    // This is also called if Windows stops listing the devices because of an error
    m_stopped = m_watcher.Stopped(winrt::auto_revoke, listed);
    m_watcher.Start();
}

WatchedDevices::~WatchedDevices()
{
    m_stopped.revoke();
    try {
        const DeviceWatcherStatus status = m_watcher.Status();
        if (status == DeviceWatcherStatus::Started || status == DeviceWatcherStatus::EnumerationCompleted)
            m_watcher.Stop();
    } catch (const winrt::hresult_error &) {
    }
}

bool WatchedDevices::listed() const
{
    const std::scoped_lock lock(m_state->mutex);
    return m_state->listed;
}

void WatchedDevices::forEach(const std::function<void(const Information &)> &read) const
{
    const std::scoped_lock lock(m_state->mutex);
    for (const auto &[id, device] : m_state->devices)
        read(device);
}
