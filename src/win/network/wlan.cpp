#include "win/network/wlan.h"

#include <QDebug>
#include <QRegularExpression>
#include <QStringDecoder>
#include <QUuid>

#include <algorithm>
#include <array>

namespace {

const QRegularExpression CONNECTION_MODE(u"<connectionMode>(.*?)</connectionMode>"_s,
                                         QRegularExpression::CaseInsensitiveOption);

QString ssidOf(const WLAN_AVAILABLE_NETWORK &network)
{
    const QByteArrayView bytes(network.dot11Ssid.ucSSID, qsizetype(network.dot11Ssid.uSSIDLength));
    QStringDecoder utf8(QStringDecoder::Utf8);
    QString ssid = utf8.decode(bytes);
    if (utf8.hasError())
        ssid = QString::fromLatin1(bytes);
    return ssid.trimmed().isEmpty() ? QString() : ssid;
}

} // namespace

win::Wlan::Wlan(DWORD sources, Notified notified)
    : m_sources(sources)
    , m_notified(std::move(notified))
{
}

win::Wlan::~Wlan()
{
    close();
}

bool win::Wlan::open()
{
    if (m_handle != nullptr)
        return true;
    DWORD version = 0;
    if (const DWORD result = WlanOpenHandle(2, nullptr, &version, &m_handle); result != ERROR_SUCCESS) {
        m_handle = nullptr;
        qWarning().noquote() << "Windows' Wi-Fi service is not available:" << errorText(result);
        return false;
    }
    const auto callback = [](PWLAN_NOTIFICATION_DATA data, PVOID context) {
        static_cast<Wlan *>(context)->m_notified(*data);
    };
    const DWORD result = WlanRegisterNotification(m_handle, m_sources, TRUE, callback, this, nullptr, nullptr);
    m_notifying = result == ERROR_SUCCESS;
    if (!m_notifying && result != ERROR_ACCESS_DENIED)
        qWarning().noquote() << "Could not watch Wi-Fi:" << errorText(result);
    return true;
}

void win::Wlan::close()
{
    if (m_handle == nullptr)
        return;
    WlanRegisterNotification(m_handle, WLAN_NOTIFICATION_SOURCE_NONE, TRUE, nullptr, nullptr, nullptr, nullptr);
    // This waits for a callback that is still running
    WlanCloseHandle(m_handle, nullptr);
    m_handle = nullptr;
    m_notifying = false;
}

QList<GUID> win::Wlan::interfaces() const
{
    WLAN_INTERFACE_INFO_LIST *list = nullptr;
    if (const DWORD result = WlanEnumInterfaces(m_handle, nullptr, &list); result != ERROR_SUCCESS) {
        qWarning().noquote() << "Could not list the Wi-Fi adapters:" << errorText(result);
        return {};
    }
    QList<GUID> interfaces;
    for (DWORD index = 0; index < list->dwNumberOfItems; ++index)
        interfaces.append(list->InterfaceInfo[index].InterfaceGuid);
    WlanFreeMemory(list);
    return interfaces;
}

QList<WLAN_AVAILABLE_NETWORK> win::Wlan::available(const GUID &adapter) const
{
    WLAN_AVAILABLE_NETWORK_LIST *list = nullptr;
    if (const DWORD result = WlanGetAvailableNetworkList(m_handle, &adapter, 0, nullptr, &list);
        result != ERROR_SUCCESS) {
        // These errors are expected without location access or if Wi-Fi is off. A scan reports both.
        if (result != ERROR_ACCESS_DENIED && result != DWORD(ERROR_NDIS_DOT11_POWER_STATE_INVALID))
            qWarning().noquote() << "Could not list the Wi-Fi networks:" << errorText(result);
        return {};
    }
    const QList<WLAN_AVAILABLE_NETWORK> networks(list->Network, list->Network + list->dwNumberOfItems);
    WlanFreeMemory(list);
    return networks;
}

QHash<QString, int> win::Wlan::connectedQualities()
{
    if (!open())
        return {};
    QHash<QString, int> qualities;
    for (const GUID &adapter : interfaces()) {
        for (const WLAN_AVAILABLE_NETWORK &network : available(adapter)) {
            if ((network.dwFlags & WLAN_AVAILABLE_NETWORK_CONNECTED) != 0) {
                qualities.insert(QUuid(adapter).toString(QUuid::WithoutBraces), int(network.wlanSignalQuality));
                break;
            }
        }
    }
    return qualities;
}

win::Wlan::Scan win::Wlan::scan()
{
    if (!open())
        return Scan::NoAdapter;
    const QList<GUID> adapters = interfaces();
    if (adapters.isEmpty())
        return Scan::NoAdapter;
    for (const GUID &adapter : adapters) {
        const DWORD result = WlanScan(m_handle, &adapter, nullptr, nullptr, nullptr);
        if (result == ERROR_SUCCESS)
            continue;
        if (result == ERROR_ACCESS_DENIED)
            return Scan::AccessDenied;
        if (result == DWORD(ERROR_NDIS_DOT11_POWER_STATE_INVALID))
            return Scan::AdapterOff;
        qWarning().noquote() << "Could not scan for Wi-Fi networks:" << errorText(result);
        return Scan::Failed;
    }
    return Scan::Started;
}

QList<win::WifiNetwork> win::Wlan::networks()
{
    if (!open())
        return {};
    QList<WifiNetwork> networks;
    for (const GUID &adapter : interfaces()) {
        // Windows lists a network once per profile and once without a profile
        for (const WLAN_AVAILABLE_NETWORK &entry : available(adapter)) {
            const QString ssid = ssidOf(entry);
            const bool connected = (entry.dwFlags & WLAN_AVAILABLE_NETWORK_CONNECTED) != 0;
            auto network = std::ranges::find(networks, ssid, &WifiNetwork::ssid);
            if (network == networks.end()) {
                networks.append({.ssid = ssid});
                network = networks.end() - 1;
            }
            network->quality = std::max(network->quality, int(entry.wlanSignalQuality));
            network->secured |= entry.bSecurityEnabled != FALSE;
            network->connected |= connected;
            if ((entry.dwFlags & WLAN_AVAILABLE_NETWORK_HAS_PROFILE) != 0 && entry.strProfileName[0] != 0
                && (connected || network->profile.isEmpty())) {
                network->profile = QString::fromWCharArray(entry.strProfileName);
                const auto mode = CONNECTION_MODE.match(profileXml(adapter, network->profile));
                network->autoConnect = !mode.hasMatch() || mode.captured(1).toLower() == u"auto";
            }
        }
    }
    return networks;
}

QString win::Wlan::profileXml(const GUID &adapter, const QString &profile) const
{
    LPWSTR text = nullptr;
    if (WlanGetProfile(m_handle, &adapter, wide(profile), nullptr, &text, nullptr, nullptr) != ERROR_SUCCESS)
        return {};
    const QString xml = QString::fromWCharArray(text);
    WlanFreeMemory(text);
    return xml;
}

void win::Wlan::forget(const QString &profile)
{
    if (!open())
        return;
    for (const GUID &adapter : interfaces()) {
        const DWORD result = WlanDeleteProfile(m_handle, &adapter, wide(profile), nullptr);
        if (result != ERROR_SUCCESS && result != ERROR_NOT_FOUND)
            qWarning().noquote() << "Could not forget the network:" << errorText(result);
    }
}

void win::Wlan::setAutoConnect(const QString &profile, bool autoConnect)
{
    if (!open())
        return;
    for (const GUID &adapter : interfaces()) {
        QString xml = profileXml(adapter, profile);
        if (xml.isEmpty())
            continue;
        xml.replace(CONNECTION_MODE,
                    u"<connectionMode>%1</connectionMode>"_s.arg(autoConnect ? u"auto"_s : u"manual"_s));
        DWORD reason = 0;
        if (WlanSetProfile(m_handle, &adapter, 0, wide(xml), nullptr, TRUE, nullptr, &reason) != ERROR_SUCCESS) {
            std::array<wchar_t, 256> text{};
            WlanReasonCodeToString(reason, DWORD(text.size()), text.data(), nullptr);
            qWarning().noquote() << "Could not change the network:" << QString::fromWCharArray(text.data());
        }
    }
}
