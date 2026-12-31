#pragma once

#include "services/systray/tray_message.h"

#include <QThread>

// Base class for the threads that receive the tray icon messages apps send to the shell
class TraySource : public QThread
{
    Q_OBJECT

public:
    // Asks the thread to stop. Call wait() to wait for it.
    virtual void stop() { quit(); }

Q_SIGNALS:
    void received(const TrayMessage &message);
    // Emitted when messages can be received. Apps can then be asked to add their icons again.
    void ready();
};
