#pragma once

#include "win/network/wlan.h"

#include <functional>
#include <memory>

// The Windows functions for the Wi-Fi list. They block, so they must not be called on the GUI thread. Tests use their
// own implementation.
class WifiService
{
public:
    // These functions are called on threads of Windows
    struct Events
    {
        // code is a WLAN_NOTIFICATION_ACM value
        std::function<void(int code)> notified;
        // Called when Wi-Fi was turned on or off
        std::function<void(bool on)> switched;
    };
    using Make = std::function<std::shared_ptr<WifiService>(const Events &events)>;

    static std::shared_ptr<WifiService> ofWindows(const Events &events);
    virtual ~WifiService() = default;

    // These functions must only be used by one thread at a time

    virtual win::Wlan::Scan scan() = 0;
    virtual QList<win::WifiNetwork> networks() = 0;
    virtual void forget(const QString &profile) = 0;
    virtual void setAutoConnect(const QString &profile, bool autoConnect) = 0;
    // Closes the connection to Windows, which also stops all notifications. It is opened again by the next call.
    virtual void close() = 0;
    // Reports whether Wi-Fi is on, immediately and after every change
    virtual void watchSwitch(bool watch) = 0;
    // Returns false if Windows doesn't allow it
    virtual bool turn(bool on) = 0;

    // These functions can be called on any thread

    // Connects to a network. If the password is empty, the saved profile is used. Returns an error from the list in
    // WifiNetworks::error.
    virtual QString connect(const QString &ssid, const QString &password, bool autoConnect, bool hidden) = 0;
    virtual void disconnect() = 0;
};
