#include "services/network/wifi_service.h"

#include "win/network/radio.h"
#include "win/text.h"

#include <QDebug>

#include <winrt/Windows.Devices.WiFi.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Security.Credentials.h>

using namespace winrt::Windows::Devices::WiFi;
using winrt::Windows::Security::Credentials::PasswordCredential;

namespace {

WiFiAdapter adapter()
{
    const auto adapters = WiFiAdapter::FindAllAdaptersAsync().get();
    return adapters.Size() > 0 ? adapters.GetAt(0) : nullptr;
}

WiFiAvailableNetwork find(const WiFiAdapter &adapter, const winrt::hstring &ssid)
{
    for (const WiFiAvailableNetwork &network : adapter.NetworkReport().AvailableNetworks()) {
        if (network.Ssid() == ssid)
            return network;
    }
    return nullptr;
}

QString errorOf(WiFiConnectionStatus status)
{
    switch (status) {
    case WiFiConnectionStatus::Success:
        return {};
    case WiFiConnectionStatus::InvalidCredential:
        return u"invalidCredential"_s;
    case WiFiConnectionStatus::NetworkNotAvailable:
        return u"networkNotAvailable"_s;
    case WiFiConnectionStatus::Timeout:
        return u"timeout"_s;
    case WiFiConnectionStatus::AccessRevoked:
        return u"accessRevoked"_s;
    case WiFiConnectionStatus::UnsupportedAuthenticationProtocol:
        return u"unsupportedAuthenticationProtocol"_s;
    default:
        return u"connectFailed"_s;
    }
}

class WindowsWifi : public WifiService
{
public:
    explicit WindowsWifi(const Events &events)
        : m_switched(events.switched)
        , m_wlan(WLAN_NOTIFICATION_SOURCE_ACM,
                 [notified = events.notified](const WLAN_NOTIFICATION_DATA &data) {
                     notified(int(data.NotificationCode));
                 })
        , m_radio(win::Radio::Kind::WiFi, events.switched)
    {
    }

    win::Wlan::Scan scan() override { return m_wlan.scan(); }
    QList<win::WifiNetwork> networks() override { return m_wlan.networks(); }
    void forget(const QString &profile) override { m_wlan.forget(profile); }
    void setAutoConnect(const QString &profile, bool autoConnect) override
    {
        m_wlan.setAutoConnect(profile, autoConnect);
    }
    void close() override { m_wlan.close(); }

    void watchSwitch(bool watch) override
    {
        if (!watch)
            m_radio.stopWatching();
        else if (const std::optional<bool> on = m_radio.watch())
            m_switched(*on);
    }
    bool turn(bool on) override { return win::Radio::turn(win::Radio::Kind::WiFi, on); }

    QString connect(const QString &ssid, const QString &password, bool autoConnect, bool hidden) override
    {
        try {
            const WiFiAdapter wifi = adapter();
            if (wifi == nullptr)
                return u"networkNotAvailable"_s;
            const winrt::hstring name(ssid.toStdWString());
            // Windows lists hidden networks without their name
            const winrt::hstring listed = hidden ? winrt::hstring() : name;
            WiFiAvailableNetwork network = find(wifi, listed);
            if (network == nullptr) {
                wifi.ScanAsync().get();
                network = find(wifi, listed);
            }
            if (network == nullptr)
                return u"networkNotAvailable"_s;
            const auto kind = autoConnect ? WiFiReconnectionKind::Automatic : WiFiReconnectionKind::Manual;
            PasswordCredential credential;
            if (!password.isEmpty())
                credential.Password(password.toStdWString());
            const auto joining = hidden                ? wifi.ConnectAsync(network, kind, credential, name)
                                 : !password.isEmpty() ? wifi.ConnectAsync(network, kind, credential)
                                                       : wifi.ConnectAsync(network, kind);
            return errorOf(joining.get().ConnectionStatus());
        } catch (const winrt::hresult_error &error) {
            qWarning().noquote() << "Could not connect to the network:" << win::text(error.message()).trimmed();
            return error.code() == E_ACCESSDENIED ? u"accessDenied"_s : u"connectFailed"_s;
        }
    }

    void disconnect() override
    {
        if (const WiFiAdapter wifi = adapter())
            wifi.Disconnect();
    }

private:
    std::function<void(bool)> m_switched;
    win::Wlan m_wlan;
    win::Radio m_radio;
};

} // namespace

std::shared_ptr<WifiService> WifiService::ofWindows(const Events &events)
{
    return std::make_shared<WindowsWifi>(events);
}
