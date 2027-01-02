#include "services/network/connection_watcher.h"

#include "core/background.h"
#include "win/network/wlan.h"

#include <QCoreApplication>
#include <QUuid>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Security.Authorization.AppCapabilityAccess.h>

using winrt::Windows::Networking::Connectivity::NetworkInformation;
using namespace winrt::Windows::Security::Authorization::AppCapabilityAccess;

// Shared by the thread and the callbacks of Windows
struct ConnectionWatcher::Thread
{
    std::mutex mutex;
    std::condition_variable wake;
    bool awake = false;
    bool stopped = false;
    bool networkChanged = true;
    bool used = false;
    // The shortest requested interval, or 0 if no widget shows the signal
    int signalInterval = 0;
    bool locationAllowed = false;
    // The exact Wi-Fi quality reported by Windows, by the ID of the adapter
    QHash<QString, int> qualities;

    template<typename Change>
    void change(Change change)
    {
        {
            const std::lock_guard lock(mutex);
            change();
            awake = true;
        }
        wake.notify_one();
    }

    void run(const std::function<void(const NetworkConnection &)> &publish);
    NetworkConnection read(win::Wlan &wlan, bool showsSignal, bool allowed);
};

ConnectionWatcher &ConnectionWatcher::instance()
{
    static QPointer<ConnectionWatcher> watcher;
    if (watcher == nullptr)
        watcher = new ConnectionWatcher;
    return *watcher;
}

ConnectionWatcher::ConnectionWatcher()
    : QObject(qApp)
    , m_thread(std::make_shared<Thread>())
{
    const auto stop = [thread = m_thread] { thread->change([&] { thread->stopped = true; }); };
    connect(qApp, &QCoreApplication::aboutToQuit, this, stop);
    background::start([this, thread = m_thread] {
        const auto token = NetworkInformation::NetworkStatusChanged([this, thread](const auto &) {
            thread->change([&] { thread->networkChanged = true; });
            background::post([this] { emit networkChanged(); });
        });
        thread->run([this](const NetworkConnection &connection) {
            background::post([this, connection] {
                m_connection = connection;
                emit changed();
            });
        });
        NetworkInformation::NetworkStatusChanged(token);
    });
}

void ConnectionWatcher::join(QObject *user, int signalInterval)
{
    if (!m_users.contains(user)) {
        connect(user, &QObject::destroyed, this, [this, user] {
            m_users.remove(user);
            updateThread(false);
        });
    }
    m_users.insert(user, signalInterval);
    // Update again to include the signal
    updateThread(true);
}

void ConnectionWatcher::updateThread(bool networkChanged)
{
    int shortest = 0;
    for (const int interval : std::as_const(m_users)) {
        if (interval > 0 && (shortest == 0 || interval < shortest))
            shortest = interval;
    }
    m_thread->change([&] {
        m_thread->used = !m_users.isEmpty();
        m_thread->signalInterval = shortest;
        m_thread->networkChanged |= networkChanged;
    });
}

void ConnectionWatcher::Thread::run(const std::function<void(const NetworkConnection &)> &publish)
{
    const AppCapability location = AppCapability::Create(L"location");
    const auto readAccess = [this, location] {
        const bool allowed = location.CheckAccess() == AppCapabilityAccessStatus::Allowed;
        change([&] {
            // Windows also sends this event for other changes of the location settings
            networkChanged |= allowed != locationAllowed;
            locationAllowed = allowed;
        });
    };
    readAccess();
    const auto token = location.AccessChanged([readAccess](const auto &, const auto &) { readAccess(); });
    win::Wlan wlan(WLAN_NOTIFICATION_SOURCE_MSM, [this](const WLAN_NOTIFICATION_DATA &data) {
        if (data.NotificationCode != wlan_notification_msm_signal_quality_change || data.pData == nullptr)
            return;
        const int quality = int(*static_cast<const ULONG *>(data.pData));
        const QString adapter = QUuid(data.InterfaceGuid).toString(QUuid::WithoutBraces);
        change([&] { qualities.insert(adapter, quality); });
    });

    NetworkConnection published;
    std::unique_lock lock(mutex);
    while (!stopped) {
        awake = false;
        NetworkConnection connection = published;
        if (used && std::exchange(networkChanged, false)) {
            const bool showsSignal = signalInterval > 0, allowed = locationAllowed;
            lock.unlock();
            connection = read(wlan, showsSignal, allowed);
            lock.lock();
        }
        const auto quality = qualities.constFind(connection.adapterId);
        const bool exact = quality != qualities.cend();
        if (connection.kind == u"wifi"_s && exact)
            connection.signal = *quality;
        if (connection != published) {
            published = connection;
            publish(connection);
        }
        const bool polls = signalInterval > 0
                           && (connection.kind == u"mobile"_s || (connection.kind == u"wifi"_s && !exact));
        const auto woken = [this] { return awake || stopped; };
        if (!polls)
            wake.wait(lock, woken);
        else if (!wake.wait_for(lock, std::chrono::milliseconds(signalInterval), woken))
            networkChanged = true;
    }
    lock.unlock();
    location.AccessChanged(token);
}

NetworkConnection ConnectionWatcher::Thread::read(win::Wlan &wlan, bool showsSignal, bool allowed)
{
    NetworkConnection connection;
    try {
        connection = readConnection().value_or(NetworkConnection());
    } catch (...) {
        background::caught(u"Could not read the network connection"_s);
    }
    QHash<QString, int> read;
    if (showsSignal && allowed && connection.kind == u"wifi"_s) {
        if (wlan.open() && wlan.notifying())
            read = wlan.connectedQualities();
    } else {
        // It is opened again on the next update and then registers for notifications with the new permission
        wlan.close();
    }
    const std::lock_guard lock(mutex);
    qualities = read;
    return connection;
}
