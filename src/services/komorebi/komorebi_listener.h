#pragma once

#include "win/system/pipe_server.h"

#include <QJsonObject>

#include <functional>
#include <memory>
#include <optional>

// The functions to communicate with komorebi through komorebic.exe. Tests replace them.
struct KomorebiCommands
{
    std::function<bool()> isRunning;
    // Returns the whole state, or nothing if it can't be read
    std::function<std::optional<QJsonObject>()> state;
    // Makes komorebi send its state to a pipe after every event. Returns the error, or an empty string on success.
    std::function<QString(const QString &pipe)> subscribe;
    std::function<void(int monitor, int workspace)> focus;

    static KomorebiCommands ofKomorebic();
};

// Listens to komorebi on its own thread until the object is destroyed. It reconnects if komorebi is restarted.
class KomorebiListener
{
public:
    // Called on the listener thread with the state after every event. It is empty if komorebi isn't running.
    using Receiver = std::function<void(const std::optional<QJsonObject> &state)>;

    KomorebiListener(const KomorebiCommands &commands, const Receiver &receive);
    ~KomorebiListener();
    Q_DISABLE_COPY_MOVE(KomorebiListener)

private:
    struct Thread;

    // The thread also owns this until it ends, because YASB doesn't wait for it
    std::shared_ptr<Thread> m_thread;
};
