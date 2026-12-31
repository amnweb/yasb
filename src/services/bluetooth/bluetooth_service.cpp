#include "services/bluetooth/bluetooth_service.h"

#include "core/background.h"
#include "services/bluetooth/bluetooth_audio.h"
#include "services/bluetooth/bluetooth_battery.h"
#include "services/bluetooth/bluetooth_reader.h"
#include "services/common/shared.h"
#include "win/handle.h"
#include "win/network/radio.h"

#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Foundation.h>

#include <atomic>

using namespace winrt::Windows::Devices::Enumeration;
using bluetoothaudio::Result;

namespace {

QString errorOf(Result result, bool connects)
{
    const QString failed = connects ? u"Failed to connect device"_s : u"Failed to disconnect device"_s;
    switch (result) {
    case Result::Done:
        return {};
    case Result::NoAudio:
        return failed + u" (no audio path; use Windows Settings)"_s;
    case Result::Refused:
        return failed + u" (audio driver request failed)"_s;
    case Result::Timeout:
        return connects ? failed + u". Is it powered on and in range?"_s : failed;
    case Result::Stopped:
        break;
    }
    return failed;
}

// Runs all work on a single thread. Only connecting a device uses a separate thread, because it takes long.
class Backend : public std::enable_shared_from_this<Backend>
{
public:
    using Tell = std::function<void(BluetoothService *)>;

    Backend(BluetoothService *owner, std::function<void(const BluetoothStatus &)> setStatus)
        : m_owner(owner)
        , m_setStatus(std::move(setStatus))
        , m_stop(CreateEventW(nullptr, TRUE, FALSE, nullptr))
    {
    }

    // These functions are called on the GUI thread

    void open()
    {
        const std::weak_ptr<Backend> weak = weak_from_this();
        const auto refreshed = [weak] {
            if (const auto self = weak.lock())
                self->requestRefresh();
        };
        submit([weak, refreshed](Backend &self) {
            self.m_radio.emplace(win::Radio::Kind::Bluetooth, [refreshed](bool) { refreshed(); });
            self.watchForDevices(refreshed);
            self.refresh();
        });
    }

    void close()
    {
        m_closed = true;
        SetEvent(m_stop.get());
        // Destroy it on its own thread, because removing the watchers waits for Windows
        m_worker.submit([self = shared_from_this()] {});
    }

    void requestRefresh()
    {
        if (!m_refreshRequested.exchange(true)) {
            submit([](Backend &self) {
                self.m_refreshRequested = false;
                self.refresh();
            });
        }
    }

    void requestScan()
    {
        if (!m_scanRequested.exchange(true))
            submit(&Backend::scan);
    }

    bool turn(bool on)
    {
        if (m_connecting || m_turning.exchange(true))
            return false;
        submit([on](Backend &self) {
            bool turned = false;
            try {
                turned = win::Radio::turn(win::Radio::Kind::Bluetooth, on);
            } catch (...) {
                background::caught(u"Could not turn Bluetooth on or off"_s);
            }
            self.refresh();
            self.m_turning = false;
            if (!turned)
                self.tellFailure(u"Unable to change Bluetooth power"_s);
        });
        return true;
    }

    void setConnected(const QString &address, bool connected)
    {
        submit([=](Backend &self) { self.connect(address, connected); });
    }

private:
    void submit(std::function<void(Backend &)> work)
    {
        m_worker.submit([weak = weak_from_this(), work = std::move(work)] {
            if (const auto self = weak.lock(); self != nullptr && !self->m_closed)
                work(*self);
        });
    }

    void tell(Tell work) const
    {
        background::post([owner = m_owner, work = std::move(work)] {
            if (owner)
                work(owner);
        });
    }
    void tellFailure(const QString &error) const
    {
        tell([error](BluetoothService *owner) { emit owner->failed(error); });
    }
    void tellStatus() const
    {
        tell([setStatus = m_setStatus, status = m_status](BluetoothService *) { setStatus(status); });
    }

    void watchForDevices(const std::function<void()> &refreshed)
    {
        const auto adapterChanged = [weak = weak_from_this()] {
            if (const auto self = weak.lock(); self != nullptr && !self->m_adapterChanged.exchange(true)) {
                self->submit([](Backend &self) {
                    self.m_adapterChanged = false;
                    // This still watches the radio of the old adapter
                    self.m_radio->stopWatching();
                    self.refresh();
                });
            }
        };
        try {
            m_reader.emplace(refreshed);
            m_adapters.emplace(winrt::Windows::Devices::Bluetooth::BluetoothAdapter::GetDeviceSelector(),
                               std::vector<winrt::hstring>(), DeviceInformationKind::DeviceInterface, adapterChanged);
        } catch (...) {
            background::caught(u"Could not watch for Bluetooth devices"_s);
        }
    }

    // Returns whether Bluetooth is on, if Windows knows it. Right after an adapter was plugged in, its devices can be
    // available before its radio.
    std::optional<bool> readRadio()
    {
        try {
            m_radio->watch();
            return win::Radio::isOn(win::Radio::Kind::Bluetooth);
        } catch (...) {
            background::caught(u"Could not read whether Bluetooth is on"_s);
            return std::nullopt;
        }
    }

    void refresh()
    {
        // Wait until the device is connected, otherwise the widgets would show an intermediate state
        if (m_connecting) {
            m_refreshLater = true;
            return;
        }
        // Windows is still listing the devices. This is called again when it has finished.
        if (m_reader && !m_reader->isReady())
            return;
        try {
            const std::optional<bool> on = readRadio();
            const QList<BluetoothDevice> devices = on.value_or(true) && m_reader ? m_reader->read(false)
                                                                                 : QList<BluetoothDevice>();
            if (on.value_or(!devices.isEmpty()))
                m_status = {true, devices};
            else
                m_status = {};
            tellStatus();
        } catch (...) {
            tellStatus();
            tellFailure(background::caught(u"Bluetooth refresh failed"_s));
        }
    }

    void scan()
    {
        try {
            if (!readRadio().value_or(false)) {
                m_scanRequested = false;
                m_status = {};
                tellStatus();
                return;
            }
            const QList<BluetoothDevice> devices = m_reader ? m_reader->read(true) : QList<BluetoothDevice>();
            m_status = {true, devices};
            m_status.devices.removeIf([](const BluetoothDevice &device) { return !device.known; });
            // Reset this before sending the result, because the receiver can request the next scan immediately
            m_scanRequested = false;
            tellStatus();
            tell([devices](BluetoothService *owner) { emit owner->scanned(devices); });
        } catch (...) {
            m_scanRequested = false;
            background::caught(u"The scan for Bluetooth devices failed"_s);
            tellFailure(u"Failed to scan for devices"_s);
        }
    }

    BluetoothDevice *find(quint64 number)
    {
        const auto device = std::ranges::find(m_status.devices, number, &BluetoothDevice::number);
        return device != m_status.devices.end() ? &*device : nullptr;
    }

    void connect(const QString &address, bool connects)
    {
        const auto device = std::ranges::find(m_status.devices, address, &BluetoothDevice::address);
        const QString refused = device == m_status.devices.end() ? u"Device not found"_s
                                : m_connecting                   ? u"Another connection is in progress"_s
                                : !device->canConnect()          ? u"Use Windows Settings to manage this device"_s
                                                                 : QString();
        if (!refused.isEmpty()) {
            tell([refused](BluetoothService *owner) { emit owner->connectionFinished(refused); });
            return;
        }
        m_connecting = true;
        background::start([self = shared_from_this(), number = device->number, name = device->name, connects] {
            QString error;
            try {
                error = errorOf(connectAudio(number, name, connects, self->m_stop.get()), connects);
            } catch (...) {
                error = background::caught(errorOf(Result::Stopped, connects));
            }
            self->submit([=](Backend &self) { self.onConnected(number, connects, error); });
        });
    }

    static Result connectAudio(quint64 number, const QString &name, bool connects, HANDLE stop)
    {
        const std::optional<bool> before = bluetoothaudio::isConnected(name);
        const Result result = bluetoothaudio::setConnected(number, name, connects, stop);
        if (result != Result::Done)
            return result;
        // The audio device wasn't active before, so its state doesn't tell whether the device was disconnected
        if (!connects && !before.value_or(false) && BluetoothReader::isConnected(number))
            return Result::Timeout;
        return result;
    }

    void onConnected(quint64 number, bool connects, const QString &error)
    {
        m_connecting = false;
        tell([error](BluetoothService *owner) { emit owner->connectionFinished(error); });
        if (BluetoothDevice *device = find(number); device != nullptr && error.isEmpty()) {
            device->setConnected(connects);
            if (connects)
                device->battery = bluetoothBattery(number);
        }
        tellStatus();
        if (std::exchange(m_refreshLater, false))
            refresh();
    }

    const QPointer<BluetoothService> m_owner;
    const std::function<void(const BluetoothStatus &)> m_setStatus;
    // Set when the service is shutting down
    const win::Handle m_stop;
    std::atomic<bool> m_closed = false;
    std::atomic<bool> m_connecting = false;
    std::atomic<bool> m_turning = false;
    std::atomic<bool> m_refreshRequested = false;
    std::atomic<bool> m_scanRequested = false;
    std::atomic<bool> m_adapterChanged = false;

    // All other members are only used on the worker thread
    bool m_refreshLater = false;
    BluetoothStatus m_status;
    std::optional<BluetoothReader> m_reader;
    std::optional<win::Radio> m_radio;
    std::optional<WatchedDevices> m_adapters;
    background::Worker m_worker;
};

class WindowsBluetooth : public BluetoothService
{
public:
    WindowsBluetooth()
        : m_backend(std::make_shared<Backend>(this, [this](const BluetoothStatus &status) { setStatus(status); }))
    {
        m_backend->open();
    }
    ~WindowsBluetooth() override { m_backend->close(); }

    void refresh() override { m_backend->requestRefresh(); }
    void scan() override { m_backend->requestScan(); }
    bool turn(bool on) override { return m_backend->turn(on); }
    void setConnected(const QString &address, bool connected) override { m_backend->setConnected(address, connected); }

private:
    std::shared_ptr<Backend> m_backend;
};

} // namespace

std::shared_ptr<BluetoothService> BluetoothService::shared()
{
    static std::weak_ptr<BluetoothService> known;
    return sharedIn(known, [] { return new WindowsBluetooth; });
}
