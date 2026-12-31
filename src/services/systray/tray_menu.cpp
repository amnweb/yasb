#include "services/systray/tray_menu.h"

#include "win/window/desktop.h"

#include <QSet>

namespace {

constexpr int LOOK_INTERVAL = 100;
// If no menu appears within this time, the click had another effect
constexpr qint64 ANSWER_TIME = 2000;
// How long the app can have the focus without an open menu, before the menu appears and after it was closed
constexpr qint64 OPENING_TIME = 1000;
constexpr qint64 CLOSING_TIME = 200;

bool isOfShell(const QString &className)
{
    static const QSet<QString> classes{u"Progman"_s, u"WorkerW"_s, u"Shell_TrayWnd"_s, u"Shell_SecondaryTrayWnd"_s};
    return classes.contains(className);
}

} // namespace

TrayMenu::TrayMenu(QObject *parent)
    : QObject(parent)
{
    m_timer.setInterval(LOOK_INTERVAL);
    connect(&m_timer, &QTimer::timeout, this, [this] { look(desktop(m_process), m_clicked.elapsed()); });
}

void TrayMenu::expect(DWORD process)
{
    m_process = process;
    m_seen = false;
    m_missingSince.reset();
    m_clicked.start();
    m_timer.start();
    if (!std::exchange(m_open, true))
        emit openChanged();
}

void TrayMenu::look(const Desktop &desktop, qint64 now)
{
    if (desktop.menuShown) {
        m_seen = true;
        m_missingSince.reset();
    } else if (!desktop.focusedProcess) {
        return;
    } else if (*desktop.focusedProcess == GetCurrentProcessId()) {
        // The focus has returned, or the app hasn't received it yet
        if (m_seen || now > ANSWER_TIME)
            close();
    } else if (desktop.windowInFront) {
        close();
    } else if (!m_missingSince) {
        m_missingSince = now;
    } else if (now - *m_missingSince >= (m_seen ? CLOSING_TIME : OPENING_TIME)) {
        close();
    }
}

void TrayMenu::close()
{
    m_timer.stop();
    if (std::exchange(m_open, false))
        emit openChanged();
}

TrayMenu::Desktop TrayMenu::desktop(DWORD process)
{
    Desktop desktop;
    // There can be hidden menu windows in addition to the open one
    for (HWND menu = nullptr; (menu = FindWindowExW(nullptr, menu, L"#32768", nullptr));)
        desktop.menuShown = desktop.menuShown || IsWindowVisible(menu);
    const HWND front = GetForegroundWindow();
    if (front == nullptr)
        return desktop;
    desktop.focusedProcess = win::processId(front);
    if (IsWindowVisible(front)) {
        const QString className = win::className(front);
        const LONG style = GetWindowLongW(front, GWL_STYLE);
        desktop.menuShown = desktop.menuShown || (desktop.focusedProcess == process && isMenu(className, style));
        desktop.windowInFront = isNormalWindow(className, style);
    }
    return desktop;
}

bool TrayMenu::isMenu(const QString &className, LONG style)
{
    return !isOfShell(className) && (style & WS_POPUP) != 0 && (style & WS_CAPTION) == 0;
}

bool TrayMenu::isNormalWindow(const QString &className, LONG style)
{
    return isOfShell(className) || (style & WS_CAPTION) != 0;
}
