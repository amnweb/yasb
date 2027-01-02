#include "bar/maximized.h"

#include "win/events/shell_hook.h"
#include "win/window/desktop.h"

#include <QCoreApplication>
#include <QPointer>

namespace {

constexpr int POLL_INTERVAL = 500;

// Whether this is a visible maximized window of another app, not of the shell or YASB
bool counts(HWND window)
{
    return IsZoomed(window) && IsWindowVisible(window) && GetWindowTextLengthW(window) > 0
           && !win::isShellWindow(window) && win::processId(window) != GetCurrentProcessId() && !win::isCloaked(window);
}

HMONITOR monitorOf(HWND window)
{
    return MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
}

} // namespace

MaximizedWindows *MaximizedWindows::instance()
{
    static QPointer<MaximizedWindows> windows;
    if (windows.isNull())
        windows = new MaximizedWindows(QCoreApplication::instance());
    return windows;
}

MaximizedWindows::MaximizedWindows(QObject *parent)
    : QObject(parent)
{
    m_timer.setInterval(POLL_INTERVAL);
    connect(&m_timer, &QTimer::timeout, this, &MaximizedWindows::poll);
}

void MaximizedWindows::follow(QObject *follower)
{
    if (m_followers.isEmpty()) {
        connect(win::ShellHook::instance(), &win::ShellHook::triggered, this, [this](int code, HWND window) {
            if (code == HSHELL_WINDOWACTIVATED || code == HSHELL_RUDEAPPACTIVATED)
                focusChanged(window);
        });
        focusChanged(GetForegroundWindow());
        m_timer.start();
    }
    m_followers.insert(follower);
}

void MaximizedWindows::unfollow(QObject *follower)
{
    if (!m_followers.remove(follower) || !m_followers.isEmpty())
        return;
    disconnect(win::ShellHook::instance(), nullptr, this, nullptr);
    m_timer.stop();
    m_windows.clear();
    m_focused = nullptr;
}

bool MaximizedWindows::isOn(HMONITOR monitor) const
{
    return std::ranges::find(m_windows, monitor) != m_windows.end();
}

void MaximizedWindows::focusChanged(HWND window)
{
    // The focus also changes when the user switches the virtual desktop or workspace. Other maximized windows can be
    // visible then.
    m_focused = window;
    QHash<HWND, HMONITOR> windows;
    for (const HWND open : win::topLevelWindows()) {
        if (counts(open))
            windows.insert(open, monitorOf(open));
    }
    if (windows != m_windows) {
        m_windows = windows;
        emit changed();
    }
}

void MaximizedWindows::poll()
{
    bool any = false;
    QSet<HWND> windows(m_windows.keyBegin(), m_windows.keyEnd());
    windows.insert(m_focused);
    for (const HWND window : std::as_const(windows))
        any = (window != nullptr && update(window)) || any;
    if (any)
        emit changed();
}

bool MaximizedWindows::update(HWND window)
{
    const HMONITOR known = m_windows.value(window);
    if (known == nullptr && !IsZoomed(window))
        return false;
    const HMONITOR monitor = counts(window) ? monitorOf(window) : nullptr;
    if (monitor == known)
        return false;
    if (monitor == nullptr)
        m_windows.remove(window);
    else
        m_windows.insert(window, monitor);
    return true;
}
