#include "services/server_monitor/server.h"

QString serverUrl(const QString &address, bool sslCheck)
{
    static const QRegularExpression SCHEME(u"^[a-z][a-z0-9+.-]*://"_s, QRegularExpression::CaseInsensitiveOption);
    QString url = address.trimmed();
    if (SCHEME.match(url).hasMatch())
        return url;
    if (url.startsWith(u"//"))
        url.remove(0, 2);
    return (sslCheck ? u"https://"_s : u"http://"_s) + url;
}

Server Server::from(const QString &name, const QString &address, bool sslCheck, bool saved)
{
    const QString trimmed = name.trimmed();
    return {trimmed.isEmpty() ? address.trimmed() : trimmed, serverUrl(address, sslCheck), saved};
}
