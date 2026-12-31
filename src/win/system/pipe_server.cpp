#include "win/system/pipe_server.h"

#include <QDebug>

win::PipeServer::PipeServer(const QString &path, DWORD bufferSize, HANDLE stop)
    : m_path(path)
    , m_bufferSize(bufferSize)
    , m_stop(stop)
    , m_pipe(CreateNamedPipeW(wide(path), PIPE_ACCESS_INBOUND | FILE_FLAG_OVERLAPPED,
                              PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1,
                              bufferSize, bufferSize, 0, nullptr))
    , m_done(CreateEventW(nullptr, TRUE, FALSE, nullptr))
{
}

// Waits for an operation and returns its error code, or ERROR_OPERATION_ABORTED after the timeout or if stop is set
DWORD win::PipeServer::finish(BOOL succeeded, DWORD timeout, DWORD *size)
{
    const DWORD error = succeeded ? ERROR_SUCCESS : GetLastError();
    if (error != ERROR_SUCCESS && error != ERROR_IO_PENDING && error != ERROR_MORE_DATA)
        return error;
    const HANDLE handles[]{m_stop, m_done.get()};
    if (WaitForMultipleObjects(2, handles, FALSE, timeout) != WAIT_OBJECT_0 + 1)
        CancelIoEx(m_pipe.get(), &m_operation);
    // Wait for this, because Windows can still write to m_operation
    return GetOverlappedResult(m_pipe.get(), &m_operation, size, TRUE) ? ERROR_SUCCESS : GetLastError();
}

bool win::PipeServer::connect(DWORD timeout)
{
    m_operation = {.hEvent = m_done.get()};
    DWORD size = 0;
    const DWORD error = finish(ConnectNamedPipe(m_pipe.get(), &m_operation), timeout, &size);
    return error == ERROR_SUCCESS || error == ERROR_PIPE_CONNECTED;
}

std::optional<QByteArray> win::PipeServer::read()
{
    QByteArray message;
    while (true) {
        const qsizetype start = message.size();
        message.resize(start + m_bufferSize);
        m_operation = {.hEvent = m_done.get()};
        DWORD size = 0;
        const DWORD error = finish(ReadFile(m_pipe.get(), message.data() + start, m_bufferSize, nullptr, &m_operation),
                                   INFINITE, &size);
        message.resize(start + size);
        if (error == ERROR_SUCCESS)
            return message;
        // A longer message arrives in several parts
        if (error != ERROR_MORE_DATA) {
            if (error != ERROR_BROKEN_PIPE && error != ERROR_OPERATION_ABORTED)
                qWarning().noquote() << "Could not read from" << m_path << "-" << errorText(error);
            return std::nullopt;
        }
    }
}
