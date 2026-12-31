#pragma once

#include <QString>
#include <QUrl>

// A server from the settings of the widget or from the popup
struct Server
{
    QString name;
    // Includes the scheme
    QString url;
    // Whether it was added in the popup
    bool saved = false;

    auto operator<=>(const Server &) const = default;

    // If name is empty, the address is used. If the address has no scheme, https is used with sslCheck and http without
    // it.
    static Server from(const QString &name, const QString &address, bool sslCheck, bool saved = false);
};

// Adds a scheme to the address if it has none
QString serverUrl(const QString &address, bool sslCheck);
