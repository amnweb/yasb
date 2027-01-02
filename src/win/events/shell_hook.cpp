#include "win/events/shell_hook.h"

#include "win/events/native_window.h"

#include <QCoreApplication>
#include <QDebug>
#include <QPointer>

win::ShellHook *win::ShellHook::instance()
{
    static QPointer<ShellHook> hook;
    if (hook.isNull())
        hook = new ShellHook(QCoreApplication::instance());
    return hook;
}

win::ShellHook::ShellHook(QObject *parent)
    : QObject(parent)
{
    const UINT shellMessage = RegisterWindowMessageW(L"SHELLHOOK");
    m_window = std::make_unique<NativeWindow>(
        L"YasbShellHook", [this, shellMessage](UINT message, WPARAM code, LPARAM window) -> std::optional<LRESULT> {
            if (message != shellMessage)
                return std::nullopt;
            emit triggered(int(code), reinterpret_cast<HWND>(window));
            return 0;
        });
    if (m_window->handle() == nullptr || !RegisterShellHookWindow(m_window->handle()))
        qCritical() << "Could not register for the shell's messages";
}

win::ShellHook::~ShellHook()
{
    if (m_window->handle() != nullptr)
        DeregisterShellHookWindow(m_window->handle());
}
