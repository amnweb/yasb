#include "services/windows/window_tracker.h"

#include "core/background.h"
#include "services/windows/app_id.h"
#include "win/events/shell_hook.h"
#include "win/events/window_events.h"
#include "win/window/desktop.h"

#include <QCoreApplication>

namespace {

WindowTracker *shared = nullptr;

// The delays for a window use coarse timers, because every window can have one at the same time and Windows only has
// 16 precise timers for each program

// Explorer changes the title of a window before its icon
constexpr int REDRAW_DELAY = 50;
constexpr int CLOAK_DELAY = 50;
constexpr int UNCLOAK_DELAY = 100;
constexpr int MONITOR_DELAY = 50;
// How long a UWP app can take to set up its window, in ms
constexpr int UWP_APP_DELAY = 500;
// How long to wait for the app of a window before it is shown as unknown, in ms
constexpr int APP_WAIT = 500;

} // namespace

WindowTracker *WindowTracker::instance()
{
    if (shared == nullptr)
        (new WindowTracker(QCoreApplication::instance()))->start();
    return shared;
}

WindowTracker::WindowTracker(QObject *parent)
    : WindowTracker(appIdOf, parent)
{
}

WindowTracker::WindowTracker(const FindApp &findApp, QObject *parent)
    : QObject(parent)
    , m_findApp(findApp)
{
    if (shared == nullptr)
        shared = this;
    m_found.setSingleShot(true);
    connect(&m_found, &QTimer::timeout, this, &WindowTracker::changed);
    m_redraw.setSingleShot(true);
    m_redraw.setInterval(REDRAW_DELAY);
    connect(&m_redraw, &QTimer::timeout, this, [this] {
        for (const HWND window : std::exchange(m_redrawn, {}))
            update(window);
    });
}

WindowTracker::~WindowTracker()
{
    if (shared == this)
        shared = nullptr;
}

void WindowTracker::start()
{
    connect(win::ShellHook::instance(), &win::ShellHook::triggered, this, &WindowTracker::shellMessage);
    win::WindowEvents *events = win::WindowEvents::instance();
    connect(events, &win::WindowEvents::triggered, this, &WindowTracker::windowEvent);
    for (const DWORD event : {EVENT_OBJECT_CLOAKED, EVENT_OBJECT_UNCLOAKED, EVENT_OBJECT_SHOW, EVENT_OBJECT_HIDE,
                              EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND})
        events->follow(event);
    const HWND front = GetForegroundWindow();
    for (const HWND window : win::topLevelWindows())
        add(window, window == front);
}

QList<OpenWindow> WindowTracker::windows() const
{
    QList<OpenWindow> windows = m_windows;
    windows.removeIf([](const OpenWindow &window) { return window.appId.isEmpty(); });
    return windows;
}

const OpenWindow *WindowTracker::find(HWND window) const
{
    const auto found = std::ranges::find(m_windows, window, &OpenWindow::handle);
    return found != m_windows.end() ? &*found : nullptr;
}

const OpenWindow *WindowTracker::findApp(const QString &appId) const
{
    const auto found = std::ranges::find(m_windows, appId, &OpenWindow::appId);
    return found != m_windows.end() ? &*found : nullptr;
}

void WindowTracker::put(const OpenWindow &window)
{
    put(window, false);
}

void WindowTracker::put(const OpenWindow &window, bool looksAgain)
{
    const auto found = std::ranges::find(m_windows, window.handle, &OpenWindow::handle);
    if (found == m_windows.end()) {
        m_windows.append(window);
        if (window.appId.isEmpty())
            lookUpApp(window, looksAgain);
    } else if (*found == window) {
        return;
    } else {
        *found = window;
    }
    emit changed();
}

// Every lookup has its own thread, so a hanging one doesn't delay the other windows
void WindowTracker::lookUpApp(const OpenWindow &window, bool looksAgain)
{
    background::run(
        this, [findApp = m_findApp, window] { return findApp(window); },
        [this, window, looksAgain](const QString &appId, const QString &error) {
            const OpenWindow *known = find(window.handle);
            // Windows reuses handles, so this could already be a window of another program
            if (known == nullptr || known->processId != window.processId)
                return;
            if (!error.isEmpty() || !appId.isEmpty()) {
                setApp(window.handle, error.isEmpty() ? appId : AppId::ofWindow(window.handle));
                return;
            }
            remove(window.handle);
            // A starting UWP app can look like a prelaunched one for a moment, so check again later
            if (looksAgain)
                addLater(window.handle, UWP_APP_DELAY);
        },
        u"Could not find a window's app"_s);
    QTimer::singleShot(APP_WAIT, Qt::CoarseTimer, this, [this, handle = window.handle] {
        const OpenWindow *known = find(handle);
        // A window that might be prelaunched stays hidden until the lookup is done
        if (known != nullptr && known->appId.isEmpty() && !known->canBePrelaunched())
            setApp(handle, AppId::ofWindow(handle));
    });
}

void WindowTracker::setApp(HWND window, const QString &appId)
{
    std::ranges::find(m_windows, window, &OpenWindow::handle)->appId = appId;
    m_found.start(0);
}

void WindowTracker::remove(HWND window)
{
    if (m_windows.removeIf([window](const OpenWindow &open) { return open.handle == window; }) > 0)
        emit changed();
}

void WindowTracker::shellMessage(int code, HWND window)
{
    const bool known = find(window) != nullptr;
    switch (code) {
    case HSHELL_WINDOWCREATED:
        known ? update(window) : add(window);
        break;
    case HSHELL_WINDOWDESTROYED:
    case HSHELL_ENDTASK:
    case HSHELL_WINDOWREPLACED:
        remove(window);
        break;
    case HSHELL_WINDOWACTIVATED:
    case HSHELL_RUDEAPPACTIVATED:
        activated(window);
        break;
    case HSHELL_REDRAW:
        if (!known) {
            add(window);
        } else {
            m_redrawn.insert(window);
            if (!m_redraw.isActive())
                m_redraw.start();
        }
        break;
    case HSHELL_FLASH:
        if (known) {
            OpenWindow flashing = *find(window);
            flashing.flashing = true;
            put(flashing);
        } else {
            add(window, false, true);
        }
        break;
    case HSHELL_WINDOWREPLACING:
        update(window);
        break;
    case HSHELL_MONITORCHANGED:
        known ? update(window) : addLater(window, MONITOR_DELAY);
        break;
    default:
        break;
    }
}

void WindowTracker::windowEvent(DWORD event, HWND window)
{
    switch (event) {
    case EVENT_OBJECT_SHOW:
        find(window) != nullptr ? update(window) : add(window);
        break;
    case EVENT_OBJECT_HIDE:
        remove(window);
        break;
    case EVENT_OBJECT_CLOAKED:
        if (find(window) != nullptr)
            QTimer::singleShot(CLOAK_DELAY, Qt::CoarseTimer, this, [this, window] { update(window); });
        break;
    case EVENT_OBJECT_UNCLOAKED:
        QTimer::singleShot(UNCLOAK_DELAY, Qt::CoarseTimer, this,
                           [this, window] { find(window) != nullptr ? update(window) : add(window); });
        break;
    case EVENT_SYSTEM_MINIMIZESTART:
    case EVENT_SYSTEM_MINIMIZEEND:
        // Other events are ignored, because a tiling window manager can activate a window that it has just minimized,
        // and a window that is being restored is still reported as minimized
        if (const OpenWindow *known = find(window)) {
            OpenWindow changed = *known;
            changed.minimized = event == EVENT_SYSTEM_MINIMIZESTART;
            put(changed);
        }
        break;
    default:
        break;
    }
}

void WindowTracker::add(HWND window, bool active, bool flashing)
{
    if (!IsWindow(window))
        return;
    OpenWindow open = OpenWindow::read(window);
    if (!open.belongsOnTaskbar()) {
        if (open.className == u"ApplicationFrameWindow"_s || open.className == u"Windows.UI.Core.CoreWindow"_s)
            addLater(window, UWP_APP_DELAY);
        return;
    }
    open.active = active;
    open.flashing = flashing;
    put(open, true);
}

void WindowTracker::addLater(HWND window, int delay)
{
    QTimer::singleShot(delay, Qt::CoarseTimer, this, [this, window] {
        if (find(window) != nullptr || !IsWindow(window))
            return;
        OpenWindow open = OpenWindow::read(window);
        if (!open.belongsOnTaskbar())
            return;
        open.active = window == GetForegroundWindow();
        put(open);
    });
}

void WindowTracker::update(HWND window)
{
    const OpenWindow *known = find(window);
    if (known == nullptr)
        return;
    OpenWindow open = *known;
    open.refresh();
    if (open.isUwpApp() || open.cloaked || open.belongsOnTaskbar())
        put(open);
    else
        remove(window);
}

void WindowTracker::activated(HWND window)
{
    // Null if the active window isn't on the taskbar, for example a bar of YASB
    if (window == nullptr)
        window = GetForegroundWindow();
    bool any = false;
    for (OpenWindow &open : m_windows) {
        const bool active = open.handle == window;
        any = any || open.active != active || (active && open.flashing);
        open.active = active;
        open.flashing = open.flashing && !active;
    }
    if (any)
        emit changed();
    if (window != nullptr && find(window) == nullptr)
        add(window, true);
}
