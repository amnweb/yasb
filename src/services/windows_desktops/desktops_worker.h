#pragma once

#include "services/windows_desktops/desktops_service.h"

#include <QTimer>

#include <winrt/base.h>

// Calls Explorer for DesktopsService. All functions run on the desktops thread.
class DesktopsWorker : public QObject
{
    Q_OBJECT

public:
    explicit DesktopsWorker(DesktopsService::Connect connect);

    void open();
    // Unregisters the listener and ends the thread
    void close();
    // Checks the connection, because Explorer may have been restarted
    void check();
    void readWindow(HWND window);
    void request(const QString &what, const std::function<void(win::VirtualDesktops &)> &work);

Q_SIGNALS:
    void stateRead(const DesktopsService::State &state);
    void windowRead(const DesktopsService::Front &front);

private:
    void connectToExplorer();
    // Combines several changes into one update, for example when the desktop is switched
    void readSoon();
    void read();
    void failed(const QString &problem, const winrt::hresult_error &error);
    // Connecting is repeated twice per second, so only log a problem once
    void warnOnce(const QString &problem);

    DesktopsService::Connect m_connect;
    std::unique_ptr<win::VirtualDesktops> m_desktops;
    QTimer m_again;
    QTimer m_read;
    QString m_problem;
};
