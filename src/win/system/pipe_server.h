#pragma once

#include "win/handle.h"

#include <QByteArray>

#include <optional>

namespace win {

// A named pipe that receives messages from one other program. The functions block until stop is set, so use a
// background thread.
class PipeServer
{
public:
    PipeServer(const QString &path, DWORD bufferSize, HANDLE stop);

    // Returns false if the pipe could not be created. win::errorText() returns the reason.
    bool isValid() const { return m_pipe.get() != INVALID_HANDLE_VALUE && m_done != nullptr; }
    // Returns whether a program has connected before the timeout
    bool connect(DWORD timeout = INFINITE);
    // Returns nothing if the program has disconnected or stop is set
    std::optional<QByteArray> read();
    // Disconnects, so that the next program can connect
    void disconnect() { DisconnectNamedPipe(m_pipe.get()); }

private:
    DWORD finish(BOOL succeeded, DWORD timeout, DWORD *size);

    QString m_path;
    DWORD m_bufferSize;
    HANDLE m_stop;
    Handle m_pipe;
    Handle m_done;
    OVERLAPPED m_operation{};
};

} // namespace win
