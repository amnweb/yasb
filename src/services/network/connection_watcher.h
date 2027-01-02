#pragma once

#include "services/network/network_connection.h"

#include <QHash>
#include <QObject>

#include <condition_variable>
#include <memory>
#include <mutex>

// The connection Windows uses for the internet, shared by all widgets. Events of Windows wake up a thread that reads
// the connection.
//
// While a widget shows the signal of a Wi-Fi connection, Windows reports every change of the exact quality if YASB has
// location access. Without it, and for mobile connections, the signal bars are read periodically.
class ConnectionWatcher : public QObject
{
    Q_OBJECT

public:
    static ConnectionWatcher &instance();

    const NetworkConnection &connection() const { return m_connection; }

    // signalInterval is how often to read the signal bars, in milliseconds. Use 0 if the widget doesn't show the
    // signal.
    void join(QObject *user, int signalInterval);

Q_SIGNALS:
    // Emitted when the internet connection has changed
    void changed();
    // Emitted for every network change in Windows. Used by widgets that show a different connection.
    void networkChanged();

private:
    struct Thread;

    ConnectionWatcher();
    void updateThread(bool networkChanged);

    NetworkConnection m_connection;
    // The users and their signal intervals
    QHash<QObject *, int> m_users;
    std::shared_ptr<Thread> m_thread;
};
