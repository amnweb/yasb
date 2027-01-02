#include "bar/app_bars.h"

#include "bar/bar_window.h"
#include "win/events/window_messages.h"
#include "win/window/app_bar.h"
#include "win/window/desktop.h"

#include <QCoreApplication>
#include <QPointer>

// The shell can report the same change of the work area many times in a row
constexpr int RECLAIM_DELAY = 100;

AppBars *AppBars::instance()
{
    static QPointer<AppBars> bars;
    if (bars.isNull())
        bars = new AppBars(QCoreApplication::instance());
    return bars;
}

AppBars::AppBars(QObject *parent)
    : QObject(parent)
{
    m_reclaim.setSingleShot(true);
    m_reclaim.setInterval(RECLAIM_DELAY);
    connect(&m_reclaim, &QTimer::timeout, this, [this] {
        for (const Entry &entry : std::as_const(m_bars))
            entry.bar->reclaimSpace();
    });
    m_addAgain.setSingleShot(true);
    m_addAgain.setInterval(0);
    connect(&m_addAgain, &QTimer::timeout, this, &AppBars::addAgain);

    win::onMessage(win::WM_APPBAR, this, [this](HWND window, WPARAM code, LPARAM value) -> std::optional<LRESULT> {
        if (code == ABN_FULLSCREENAPP)
            fullscreenChanged(window, value != 0);
        else if (code == ABN_POSCHANGED && !m_bars.isEmpty())
            m_reclaim.start();
        return std::nullopt;
    });
    // Explorer sends this message to all top-level windows after a restart, so it arrives several times
    win::onMessage(RegisterWindowMessageW(L"TaskbarCreated"), this,
                   [this](HWND, WPARAM, LPARAM) -> std::optional<LRESULT> {
                       if (!m_bars.isEmpty() && !m_ignoring)
                           m_addAgain.start();
                       return std::nullopt;
                   });
}

void AppBars::add(BarWindow *bar)
{
    m_bars.insert(bar->handle(), {bar});
}

void AppBars::remove(BarWindow *bar)
{
    m_bars.remove(bar->handle());
}

void AppBars::ignoreTaskbarCreated()
{
    m_ignoring = true;
    QTimer::singleShot(0, this, [this] { m_ignoring = false; });
}

void AppBars::addAgain()
{
    for (const Entry &entry : std::as_const(m_bars)) {
        if (!entry.bar->hasAppBar())
            continue;
        qInfo().noquote() << "Registering bar" << entry.bar->name() << "again after Explorer restarted";
        entry.bar->removeAppBar();
        entry.bar->updateAppBar();
    }
}

void AppBars::fullscreenChanged(HWND window, bool opened)
{
    const auto found = m_bars.find(window);
    if (found == m_bars.end() || !found->bar->hidesOnFullscreen() || found->onTop != opened)
        return;
    if (opened) {
        const HWND front = GetForegroundWindow();
        if (front != nullptr && (win::processId(front) == GetCurrentProcessId() || win::isShellWindow(front)))
            return;
    }
    SetWindowPos(window, opened ? HWND_BOTTOM : HWND_TOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE);
    found->onTop = !opened;
}
