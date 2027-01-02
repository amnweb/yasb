#pragma once

#include <QObject>
#include <QStringList>
#include <QtQmlIntegration/qqmlintegration.h>

// Provides the uptime of Windows and the actions for the power menu
class PowerSession : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // In seconds, updated by refresh()
    Q_PROPERTY(int uptime READ uptime NOTIFY uptimeChanged)

public:
    using QObject::QObject;

    int uptime() const { return m_uptime; }
    Q_INVOKABLE void refresh();
    // lock, signout, sleep, hibernate, restart, shutdown, force_restart or force_shutdown
    Q_INVOKABLE void run(const QString &action);

    // Returns the arguments for shutdown.exe, which is started after YASB has exited. Empty for all other actions.
    static QStringList shutdownArguments(const QString &action);

Q_SIGNALS:
    void uptimeChanged();

private:
    int m_uptime = 0;
};
