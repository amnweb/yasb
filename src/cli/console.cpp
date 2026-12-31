#include "cli/console.h"

#include "win/windows.h"

namespace {

bool isTerminal(HANDLE handle)
{
    DWORD mode = 0;
    return GetConsoleMode(handle, &mode);
}

void write(DWORD stream, const QString &text)
{
    const HANDLE handle = GetStdHandle(stream);
    DWORD written = 0, mode = 0;
    if (!GetConsoleMode(handle, &mode)) {
        const QByteArray bytes = text.toUtf8();
        WriteFile(handle, bytes.constData(), DWORD(bytes.size()), &written, nullptr);
        return;
    }
    // Consoles don't interpret color codes unless this is enabled
    SetConsoleMode(handle, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    WriteConsoleW(handle, text.utf16(), DWORD(text.size()), &written, nullptr);
}

std::stop_source interrupted;

BOOL WINAPI onInterrupt(DWORD event)
{
    if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT)
        return FALSE;
    interrupted.request_stop();
    return TRUE;
}

} // namespace

std::stop_token console::stopOnInterrupt()
{
    SetConsoleCtrlHandler(onInterrupt, TRUE);
    return interrupted.get_token();
}

void console::showProgress(const QString &text, bool isLast)
{
    // In a file, every progress step would be a separate line
    if (!isTerminal(GetStdHandle(STD_OUTPUT_HANDLE))) {
        if (isLast)
            print(text);
        return;
    }
    write(STD_OUTPUT_HANDLE, u"\r\033[K"_s + text + (isLast ? u"\n"_s : QString()));
}

void console::print(const QString &text)
{
    write(STD_OUTPUT_HANDLE, text + u'\n');
}

void console::printError(const QString &text)
{
    write(STD_ERROR_HANDLE, text + u'\n');
}

bool console::isColored(bool errors)
{
    return !qEnvironmentVariableIsSet("NO_COLOR")
           && isTerminal(GetStdHandle(errors ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE));
}

QString console::ask(const QString &question)
{
    write(STD_OUTPUT_HANDLE, question);
    wchar_t line[256];
    if (isTerminal(GetStdHandle(STD_INPUT_HANDLE))) {
        DWORD read = 0;
        if (!ReadConsoleW(GetStdHandle(STD_INPUT_HANDLE), line, ARRAYSIZE(line), &read, nullptr) || read == 0)
            return QString(); // Ctrl+C
        return QString::fromWCharArray(line, read).trimmed();
    }
    return fgetws(line, ARRAYSIZE(line), stdin) ? QString::fromWCharArray(line).trimmed() : QString();
}
