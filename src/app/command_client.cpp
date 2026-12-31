#include "app/command_client.h"

#include "app/command_server.h"
#include "core/paths.h"

#include <QProcess>

HANDLE commands::openPipe(const char *name, DWORD access)
{
    const QString path = u"\\\\.\\pipe\\"_s + QLatin1StringView(name);
    for (;;) {
        const HANDLE pipe = CreateFileW(win::wide(path), access, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        // Another yasbc is using the pipe at the moment
        if (pipe != INVALID_HANDLE_VALUE || GetLastError() != ERROR_PIPE_BUSY || !WaitNamedPipeW(win::wide(path), 2000))
            return pipe;
    }
}

QString commands::send(const QString &command)
{
    const HANDLE pipe = openPipe(pipes::COMMANDS, GENERIC_READ | GENERIC_WRITE);
    if (pipe == INVALID_HANDLE_VALUE)
        return u"Failed to connect to YASB. Pipe not found. It may not be running."_s;
    const QByteArray bytes = command.toUtf8();
    char answer[256];
    DWORD size = 0;
    const bool done = WriteFile(pipe, bytes.constData(), DWORD(bytes.size()), &size, nullptr)
                      && ReadFile(pipe, answer, sizeof answer, &size, nullptr);
    const QString error = win::errorText();
    CloseHandle(pipe);
    if (!done)
        return u"YASB did not take the command: "_s + error;
    if (const QByteArray text(answer, size); text != pipes::ACCEPTED)
        return u"Received unexpected response: "_s + QString::fromUtf8(text);
    return {};
}

QString commands::yasbProgram()
{
    return paths::programDir() + u"/yasb.exe"_s;
}

bool commands::startYasb()
{
    // YASB writes to yasb.log, so its output shouldn't appear in this terminal
    QProcess yasb;
    yasb.setProgram(yasbProgram());
    yasb.setWorkingDirectory(paths::programDir());
    yasb.setStandardOutputFile(QProcess::nullDevice());
    yasb.setStandardErrorFile(QProcess::nullDevice());
    return yasb.startDetached();
}
