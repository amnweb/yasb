#include "services/quick_launch/providers/providers.h"
#include "services/quick_launch/result_text.h"
#include "win/network/network_adapters.h"

#include <QHostInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QTimer>

namespace {

// Delay before sending a request while the user is typing, in milliseconds
constexpr int TYPING = 400;

const QList<Tool> &tools()
{
    static const QList<Tool> all{
        {u"info"_s, u"My Interfaces"_s, u"Show local network interfaces with IP and MAC"_s},
        {u"public"_s, u"Public IP"_s, u"Fetch your external IP address (online)"_s},
        {u"calc"_s, u"Subnet Calculator"_s, u"Calculate network, broadcast, host range from CIDR"_s},
        {u"check"_s, u"IP Check"_s, u"Analyze an IP address (type, class, binary, hex)"_s},
        {u"dns"_s, u"DNS Lookup"_s, u"Resolve a hostname to IP addresses"_s},
        {u"mac"_s, u"MAC Addresses"_s, u"List MAC addresses of all network adapters"_s},
    };
    return all;
}

SearchResult hint(const QString &title, const QString &description)
{
    return {.title = title, .description = description, .icon = quickLaunchIcon(u"ip-info"_s)};
}

SearchResult loading(const QString &title, const QString &description)
{
    SearchResult result = hint(title, description);
    result.isLoading = true;
    return result;
}

SearchResult row(const QString &title, const QString &description, const QString &text)
{
    SearchResult result = hint(title, description);
    result.data[u"text"_s] = text;
    result.actions = {{u"copy"_s, u"Copy to clipboard"_s}};
    return result;
}

// A name with a value. Selecting it copies the value.
SearchResult fact(const QString &name, const QString &value, const QString &description = u"Click to copy"_s)
{
    return row(name + u": "_s + value, description, value);
}

// Formats the MAC address like Windows
QString hardwareAddress(const QNetworkInterface &adapter)
{
    return adapter.hardwareAddress().replace(u':', u'-');
}

// All network adapters except the loopback adapter
QList<QNetworkInterface> adapters()
{
    QList<QNetworkInterface> found = QNetworkInterface::allInterfaces();
    found.removeIf([](const QNetworkInterface &adapter) {
        return adapter.flags().testFlag(QNetworkInterface::IsLoopBack)
               || (adapter.hardwareAddress().isEmpty() && adapter.addressEntries().isEmpty());
    });
    return found;
}

QList<SearchResult> interfaces()
{
    QList<SearchResult> rows{fact(u"Hostname"_s, QHostInfo::localHostName())};
    for (const QNetworkInterface &adapter : adapters()) {
        const QString name = adapter.humanReadableName(), description = win::adapterDescription(adapter.index());
        QString ipv4, mask, ipv6;
        for (const QNetworkAddressEntry &entry : adapter.addressEntries()) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol && ipv4.isEmpty()) {
                ipv4 = entry.ip().toString();
                mask = u"mask "_s + entry.netmask().toString();
            } else if (entry.ip().protocol() == QAbstractSocket::IPv6Protocol && ipv6.isEmpty()) {
                ipv6 = entry.ip().toString().section(u'%', 0, 0);
            }
        }
        QStringList parts{ipv4, mask, hardwareAddress(adapter)};
        parts.removeAll(QString());
        rows.append(row(description.isEmpty() ? name : u"%1 (%2)"_s.arg(name, description), parts.join(u" | "_s),
                        parts.value(0, name)));
        if (!ipv6.isEmpty())
            rows.append(row(u"  IPv6: "_s + ipv6, name + u" - Click to copy"_s, ipv6));
    }
    return rows;
}

QList<SearchResult> hardwareAddresses()
{
    QList<SearchResult> rows;
    for (const QNetworkInterface &adapter : adapters()) {
        if (!adapter.hardwareAddress().isEmpty())
            rows.append(
                fact(adapter.humanReadableName(), hardwareAddress(adapter), win::adapterDescription(adapter.index())));
    }
    if (rows.isEmpty())
        return {hint(u"No MAC addresses found"_s, u"There are no network adapters"_s)};
    return rows;
}

QList<SearchResult> subnet(const QString &text)
{
    if (text.isEmpty())
        return {hint(u"Type a CIDR notation after 'calc'"_s, u"e.g. ip calc 192.168.1.0/24"_s)};
    const QHostAddress typed(text.section(u'/', 0, 0));
    const bool isV4 = typed.protocol() == QAbstractSocket::IPv4Protocol;
    const auto [network,
                length] = QHostAddress::parseSubnet(text.contains(u'/') ? text : text + (isV4 ? u"/32"_s : u"/128"_s));
    if (typed.isNull() || length < 0)
        return {hint(u"Invalid CIDR notation"_s, u"Could not parse '%1'"_s.arg(text))};
    const QString cidr = u"%1/%2"_s.arg(network.toString()).arg(length);
    QList<SearchResult> rows{fact(u"Network"_s, network.toString(), u"/%1"_s.arg(length))};
    const int hostBits = (isV4 ? 32 : 128) - length;
    if (!isV4) {
        const QString count = hostBits < 63 ? grouped(double(qint64(1) << hostBits), 0) : u"2^%1"_s.arg(hostBits);
        rows << row(u"Total Addresses: "_s + count, u"Click to copy"_s, count) << fact(u"CIDR"_s, cidr);
        return rows;
    }
    const quint64 count = quint64(1) << hostBits;
    const quint32 first = network.toIPv4Address(), wildcard = quint32(count - 1);
    const QString broadcast = QHostAddress(first | wildcard).toString();
    // The network and broadcast addresses can't be used for hosts, except in /31 and /32 networks
    const quint64 hosts = length < 31 ? count - 2 : count;
    rows << fact(u"Broadcast"_s, broadcast) << fact(u"Netmask"_s, QHostAddress(~wildcard).toString())
         << fact(u"Wildcard"_s, QHostAddress(wildcard).toString())
         << row(u"Total Hosts: "_s + grouped(double(hosts), 0), u"Total addresses: "_s + grouped(double(count), 0),
                QString::number(hosts));
    if (length < 31)
        rows << fact(u"Host Range"_s, u"%1 - %2"_s.arg(QHostAddress(first + 1).toString(),
                                                       QHostAddress((first | wildcard) - 1).toString()));
    rows << fact(u"CIDR"_s, cidr);
    return rows;
}

// Converts the bytes to a single decimal number
QString decimal(QByteArray bytes)
{
    QString digits;
    while (std::ranges::any_of(bytes, [](char byte) { return byte != 0; })) {
        int rest = 0;
        for (char &byte : bytes) {
            const int value = rest * 256 + uchar(byte);
            byte = char(value / 10);
            rest = value % 10;
        }
        digits.prepend(QChar(u'0' + rest));
    }
    return digits.isEmpty() ? u"0"_s : digits;
}

SearchResult typeOf(const QHostAddress &address)
{
    const bool isV4 = address.protocol() == QAbstractSocket::IPv4Protocol;
    QString type = u"Public"_s, description = u"Globally routable address"_s;
    if (address.isLoopback()) {
        type = u"Loopback"_s;
        description = u"Loopback address"_s;
    } else if (address.isLinkLocal()) {
        type = u"Link-Local"_s;
        description = u"Link-local address"_s;
    } else if (address.isMulticast()) {
        type = u"Multicast"_s;
        description = u"Multicast address"_s;
    } else if (address.isPrivateUse()) {
        type = u"Private"_s;
        description = isV4 ? u"RFC 1918 private address"_s : u"Unique local address"_s;
    } else if (!address.isGlobal()) {
        type = u"Reserved"_s;
        description = u"Reserved address"_s;
    }
    return row(u"Type: "_s + type, description, type);
}

QList<SearchResult> check(const QString &text)
{
    if (text.isEmpty())
        return {hint(u"Type an IP address after 'check'"_s, u"e.g. ip check 192.168.1.1"_s)};
    const QHostAddress address(text);
    const bool isV4 = address.protocol() == QAbstractSocket::IPv4Protocol;
    // Only accept complete IPv4 addresses, because Windows also accepts 1 as 0.0.0.1
    if (address.isNull() || (isV4 && text.count(u'.') != 3))
        return {hint(u"Invalid IP address"_s, u"Could not parse '%1'"_s.arg(text))};
    QByteArray bytes;
    if (isV4) {
        const quint32 value = address.toIPv4Address();
        for (int shift = 24; shift >= 0; shift -= 8)
            bytes.append(char(value >> shift));
    } else {
        const Q_IPV6ADDR value = address.toIPv6Address();
        bytes = QByteArray(reinterpret_cast<const char *>(value.c), 16);
    }
    const auto joined = [&bytes](int base, int digits) {
        QStringList parts;
        for (const char byte : std::as_const(bytes))
            parts.append(u"%1"_s.arg(uchar(byte), digits, base, u'0').toUpper());
        return parts.join(u'.');
    };
    QList<SearchResult> rows{
        row(address.toString(), isV4 ? u"Version: IPv4"_s : u"Version: IPv6"_s, address.toString()), typeOf(address)};
    const QString hex = QString::fromLatin1(bytes.toHex());
    QString reverse;
    if (isV4) {
        const int first = uchar(bytes[0]);
        const QString group = first < 128   ? u"A"_s
                              : first < 192 ? u"B"_s
                              : first < 224 ? u"C"_s
                              : first < 240 ? u"D (Multicast)"_s
                                            : u"E (Reserved)"_s;
        rows << fact(u"Class"_s, group) << fact(u"Binary"_s, joined(2, 8)) << fact(u"Hex"_s, joined(16, 2));
        for (const char byte : std::as_const(bytes))
            reverse.prepend(u"%1."_s.arg(uchar(byte)));
        reverse += u"in-addr.arpa"_s;
    } else {
        QStringList groups;
        for (int i = 0; i < 32; i += 4)
            groups.append(hex.mid(i, 4));
        rows << fact(u"Expanded"_s, groups.join(u':'));
        for (const QChar digit : hex)
            reverse.prepend(QString(digit) + u'.');
        reverse += u"ip6.arpa"_s;
    }
    rows << fact(u"Integer"_s, decimal(bytes)) << fact(u"Reverse DNS"_s, reverse);
    return rows;
}

class IpInfo : public Provider
{
public:
    explicit IpInfo(const ProviderSettings &settings)
        : Provider(settings)
    {
        m_typing.setSingleShot(true);
        connect(&m_typing, &QTimer::timeout, this, &IpInfo::lookUp);
    }

    bool accepts(const QString &) const override { return false; }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        const auto [tool, rest] = splitCommand(text);
        if (tool == u"info")
            return interfaces();
        if (tool == u"mac")
            return hardwareAddresses();
        if (tool == u"calc")
            return subnet(rest);
        if (tool == u"check")
            return check(rest);
        if (tool == u"dns")
            return names(rest);
        if (tool == u"public")
            return publicAddress();
        const QList<SearchResult> rows = toolRows(tools(), quickLaunchIcon(u"ip-info"_s), text);
        return rows.isEmpty() ? toolRows(tools(), quickLaunchIcon(u"ip-info"_s)) : rows;
    }

    Outcome open(const SearchResult &result) override
    {
        if (!result.data.contains(u"text"_s))
            return Stay;
        copy(result.data[u"text"_s].toString());
        return Close;
    }

    Outcome runAction(const QString &, const SearchResult &result) override { return open(result); }

    // Load the addresses again next time, because the PC may be in a different network
    void popupClosed() override
    {
        m_public.clear();
        m_names.clear();
    }

private:
    QList<SearchResult> names(const QString &host)
    {
        if (host.isEmpty())
            return {hint(u"Type a hostname after 'dns'"_s, u"e.g. ip dns google.com"_s)};
        if (m_names.contains(host))
            return m_names[host];
        m_host = host;
        m_typing.start(TYPING);
        return {loading(u"DNS: "_s + host, u"Looking it up..."_s)};
    }

    void lookUp()
    {
        QHostInfo::lookupHost(m_host, this, [this, host = m_host](const QHostInfo &info) {
            QList<SearchResult> ipv4, ipv6;
            for (const QHostAddress &address : info.addresses()) {
                const bool isV4 = address.protocol() == QAbstractSocket::IPv4Protocol;
                (isV4 ? ipv4 : ipv6).append(fact(isV4 ? u"IPv4"_s : u"IPv6"_s, address.toString()));
            }
            if (info.error() == QHostInfo::NoError)
                m_names[host] = QList{fact(u"DNS"_s, host,
                                           u"Found %1 IPv4, %2 IPv6 addresses"_s.arg(ipv4.size()).arg(ipv6.size()))}
                                + ipv4 + ipv6;
            else
                m_names[host] = {hint(u"Could not resolve '%1'"_s.arg(host), u"DNS lookup failed"_s)};
            emit changed();
        });
    }

    QList<SearchResult> publicAddress()
    {
        if (!m_public.isEmpty())
            return m_public;
        if (!std::exchange(m_asking, true)) {
            // Without an API key, only HTTP is supported
            QNetworkRequest request(QUrl(option(u"server"_s, u"http://ip-api.com"_s)
                                         + u"/json/?fields=query,isp,org,city,regionName,country,timezone,as"_s));
            request.setTransferTimeout(10'000);
            fetch(request, [this](const http::Reply &reply) {
                m_asking = false;
                const QJsonObject answer = QJsonDocument::fromJson(reply.body).object();
                if (answer[u"query"].toString().isEmpty()) {
                    qWarning().noquote() << "Could not read the public IP address -" << reply.error;
                    m_public = {hint(u"Could not fetch public IP"_s, u"Check your internet connection"_s)};
                } else {
                    m_public = factsOf(answer);
                }
                emit changed();
            });
        }
        return {loading(u"Fetching public IP..."_s, u"From ip-api.com"_s)};
    }

    static QList<SearchResult> factsOf(const QJsonObject &answer)
    {
        QStringList place{answer[u"city"].toString(), answer[u"regionName"].toString(), answer[u"country"].toString()};
        place.removeAll(QString());
        const QString provider = answer[u"isp"].toString(), organization = answer[u"org"].toString();
        QList<SearchResult> rows;
        for (const auto &[name, value] : std::initializer_list<std::pair<QString, QString>>{
                 {u"Public IP"_s, answer[u"query"].toString()},
                 {u"ISP"_s, provider},
                 {u"Organization"_s, organization == provider ? QString() : organization},
                 {u"Location"_s, place.join(u", "_s)},
                 {u"Timezone"_s, answer[u"timezone"].toString()},
                 {u"AS"_s, answer[u"as"].toString()}}) {
            if (!value.isEmpty())
                rows.append(fact(name, value));
        }
        return rows;
    }

    // The key is the host
    QHash<QString, QList<SearchResult>> m_names;
    QString m_host;
    QTimer m_typing;
    QList<SearchResult> m_public;
    bool m_asking = false;
};

} // namespace

Provider *makeIpInfo(const ProviderSettings &settings)
{
    return new IpInfo(settings);
}
