#include "services/network/wifi_networks.h"

#include <QDebug>

#include <tuple>

using namespace std::chrono_literals;
using Scan = win::Wlan::Scan;

namespace {

// Some adapters never report that a scan has finished
constexpr auto SCAN_TIMEOUT = 10s;
constexpr auto ERROR_SHOWN = 4s;

QString scanError(Scan result)
{
    switch (result) {
    case Scan::AccessDenied:
        return u"accessDenied"_s;
    case Scan::Failed:
        return u"scanFailed"_s;
    default:
        return {};
    }
}

// The name of the saved profile for a network, or an empty string
QString profileOf(WifiService &service, const QString &ssid)
{
    const QList<win::WifiNetwork> networks = service.networks();
    const auto network = std::ranges::find(networks, ssid, &win::WifiNetwork::ssid);
    return network != networks.end() ? network->profile : QString();
}

} // namespace

WifiNetworks::WifiNetworks(QObject *parent)
    : WifiNetworks(&WifiService::ofWindows, parent)
{
}

WifiNetworks::WifiNetworks(const WifiService::Make &make, QObject *parent)
    : QObject(parent)
{
    const auto tell = teller();
    m_service = make({.notified = [tell](int code) { tell([code](WifiNetworks &wifi) { wifi.onNotification(code); }); },
                      .switched = [tell](bool on) { tell([on](WifiNetworks &wifi) { wifi.onSwitched(on); }); }});

    m_scanTimeout.setSingleShot(true);
    m_scanTimeout.setInterval(SCAN_TIMEOUT);
    connect(&m_scanTimeout, &QTimer::timeout, this, [this] {
        setScanning(false);
        readNetworks();
    });
    m_errorShown.setSingleShot(true);
    m_errorShown.setInterval(ERROR_SHOWN);
    connect(&m_errorShown, &QTimer::timeout, this, [this] {
        if (!m_error.isEmpty()) {
            m_error.clear();
            emit stateChanged();
        }
    });
}

WifiNetworks::~WifiNetworks()
{
    // Destroy it on the worker thread, because this waits for Windows
    m_worker.submit([service = std::move(m_service)] {});
}

std::function<void(std::function<void(WifiNetworks &)>)> WifiNetworks::teller()
{
    return [self = QPointer(this)](std::function<void(WifiNetworks &)> work) {
        background::post([self, work = std::move(work)] {
            if (self)
                work(*self);
        });
    };
}

void WifiNetworks::ask(std::function<void(WifiService &)> work)
{
    m_worker.submit([service = m_service, work = std::move(work)] { work(*service); });
}

void WifiNetworks::askApart(std::function<void(WifiService &)> work)
{
    background::start([service = m_service, work = std::move(work)] { work(*service); });
}

void WifiNetworks::setWatching(bool watching)
{
    if (watching == m_watching)
        return;
    m_watching = watching;
    emit settingsChanged();
    if (watching) {
        // This reports whether Wi-Fi is on. A scan is started when it is turned on.
        ask([](WifiService &service) { service.watchSwitch(true); });
        if (m_enabled)
            scan();
    } else {
        ask([](WifiService &service) {
            service.watchSwitch(false);
            service.close();
        });
        m_scanTimeout.stop();
        setScanning(false);
    }
}

void WifiNetworks::setScanning(bool scanning)
{
    if (scanning != m_scanning) {
        m_scanning = scanning;
        emit scanningChanged();
    }
}

void WifiNetworks::scan()
{
    if (m_scanning)
        return;
    m_scanTimeout.start();
    setScanning(true);
    ask([tell = teller()](WifiService &service) {
        const Scan result = service.scan();
        // Show the networks of the last scan until the new one has finished
        const auto networks = result == Scan::Started ? service.networks() : QList<win::WifiNetwork>();
        tell([result, networks](WifiNetworks &wifi) { wifi.onScanned(result, networks); });
    });
}

void WifiNetworks::onScanned(Scan result, const QList<win::WifiNetwork> &networks)
{
    // Only emit the signal if something has changed, because a handler may start another scan
    const auto state = [this] { return std::tuple(m_available, m_enabled, m_error); };
    const auto before = state();
    m_available = result != Scan::NoAdapter;
    if (result == Scan::Started || result == Scan::AdapterOff)
        m_enabled = result == Scan::Started;
    if (result != Scan::Started) {
        m_scanTimeout.stop();
        m_errorShown.stop();
        m_error = scanError(result);
        m_networks.update({});
        setScanning(false);
    } else if (!m_errorShown.isActive()) {
        // Clear only the scan error. Connection errors are shown for a fixed time.
        m_error.clear();
    }
    if (state() != before)
        emit stateChanged();
    if (result == Scan::Started)
        onNetworks(networks);
}

void WifiNetworks::readNetworks()
{
    if (!m_watching)
        return;
    ask([tell = teller()](WifiService &service) {
        const auto networks = service.networks();
        tell([networks](WifiNetworks &wifi) { wifi.onNetworks(networks); });
    });
}

void WifiNetworks::onNetworks(const QList<win::WifiNetwork> &networks)
{
    // Between two scans, an adapter can report an empty list for a moment. Keep the old list in that case.
    if (m_watching && (!networks.isEmpty() || m_networks.count() == 0))
        m_networks.update(networks);
}

void WifiNetworks::afterChange()
{
    if (m_watching)
        readNetworks();
    else
        // The change has opened the service again, but nobody is watching any more
        ask([](WifiService &service) { service.close(); });
}

void WifiNetworks::onNotification(int code)
{
    switch (code) {
    case wlan_notification_acm_scan_complete:
    case wlan_notification_acm_scan_fail:
        m_scanTimeout.stop();
        setScanning(false);
        break;
    case wlan_notification_acm_interface_arrival:
    case wlan_notification_acm_interface_removal:
        if (m_watching)
            scan();
        break;
    }
    switch (code) {
    case wlan_notification_acm_scan_complete:
    case wlan_notification_acm_scan_list_refresh:
    case wlan_notification_acm_connection_complete:
    case wlan_notification_acm_disconnected:
    case wlan_notification_acm_profile_change:
        readNetworks();
        break;
    }
}

void WifiNetworks::onSwitched(bool on)
{
    if (on == m_enabled)
        return;
    m_enabled = on;
    if (!on) {
        // If Wi-Fi is off, the running scan never finishes, so cancel it
        m_scanTimeout.stop();
        m_networks.update({});
        if (m_error == scanError(Scan::AccessDenied) || m_error == scanError(Scan::Failed))
            m_error.clear();
        setScanning(false);
    }
    emit stateChanged();
    if (on && m_watching)
        scan();
}

void WifiNetworks::setEnabled(bool enabled)
{
    ask([tell = teller(), enabled](WifiService &service) {
        if (!service.turn(enabled))
            tell([](WifiNetworks &wifi) { wifi.fail(u"radioDenied"_s); });
    });
}

void WifiNetworks::connectTo(const QString &ssid, const QString &password, bool autoConnect)
{
    connectNetwork(ssid, password, autoConnect, false);
}

void WifiNetworks::connectHidden(const QString &ssid, const QString &password, bool autoConnect)
{
    connectNetwork(ssid, password, autoConnect, true);
}

void WifiNetworks::connectNetwork(const QString &ssid, const QString &password, bool autoConnect, bool hidden)
{
    if (connecting() || ssid.isEmpty())
        return;
    m_connectingTo = hidden ? QString() : ssid;
    m_errorShown.stop();
    m_error.clear();
    emit stateChanged();
    askApart([=, tell = teller()](WifiService &service) {
        const QString error = service.connect(ssid, password, autoConnect, hidden);
        tell([error](WifiNetworks &wifi) {
            wifi.m_connectingTo.reset();
            if (error.isEmpty())
                emit wifi.stateChanged();
            else
                wifi.fail(error);
            wifi.readNetworks();
        });
    });
}

void WifiNetworks::fail(const QString &error)
{
    qWarning().noquote() << "Wi-Fi:" << error;
    m_error = error;
    m_errorShown.start();
    emit stateChanged();
}

void WifiNetworks::disconnectNetwork()
{
    askApart([tell = teller()](WifiService &service) {
        service.disconnect();
        tell(&WifiNetworks::afterChange);
    });
}

void WifiNetworks::forget(const QString &ssid)
{
    ask([tell = teller(), ssid](WifiService &service) {
        if (const QString profile = profileOf(service, ssid); !profile.isEmpty())
            service.forget(profile);
        tell(&WifiNetworks::afterChange);
    });
}

void WifiNetworks::setAutoConnect(const QString &ssid, bool autoConnect)
{
    const auto network = std::ranges::find(m_networks.rows(), ssid, &win::WifiNetwork::ssid);
    const bool connected = network != m_networks.rows().end() && network->connected;
    ask([tell = teller(), ssid, autoConnect, connected](WifiService &service) {
        const QString profile = profileOf(service, ssid);
        if (!profile.isEmpty())
            service.setAutoConnect(profile, autoConnect);
        tell(&WifiNetworks::afterChange);
        if (profile.isEmpty() || !connected)
            return;
        // Windows disconnects if the profile that is in use is changed
        tell([ssid, autoConnect](WifiNetworks &wifi) {
            wifi.askApart([tell = wifi.teller(), ssid, autoConnect](WifiService &service) {
                service.connect(ssid, {}, autoConnect, false);
                tell(&WifiNetworks::afterChange);
            });
        });
    });
}
