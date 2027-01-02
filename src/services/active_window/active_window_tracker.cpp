#include "services/active_window/active_window_tracker.h"

#include "core/text_format.h"
#include "icons/icon_service.h"
#include "win/events/shell_hook.h"
#include "win/events/window_events.h"
#include "win/system/process.h"
#include "win/window/desktop.h"

namespace {

// Minimum time between updates for windows that change their title many times per second
constexpr int RENAME_INTERVAL = 250;

// If one of these windows gets the focus, there is no active window
bool isNoWindow(const QString &title)
{
    static const QStringList titles{u" "_s,       u"FolderView"_s, u"Program Manager"_s,
                                    u"YasbBar"_s, u"Search"_s,     u"Start"_s};
    return titles.contains(title);
}

bool isPassedOver(const OpenWindow &window)
{
    static const QStringList classes{u"WorkerW"_s, u"TopLevelWindowForOverflowXamlIsland"_s, u"Shell_TrayWnd"_s,
                                     u"Shell_SecondaryTrayWnd"_s, u"Windows.UI.Core.CoreWindow"_s};
    static const QStringList processes{u"SearchHost.exe"_s, u"komorebi.exe"_s, u"yasb.exe"_s, u"Flow.Launcher.exe"_s};
    return window.title.trimmed().isEmpty() || isNoWindow(window.title.trimmed()) || classes.contains(window.className)
           || processes.contains(window.process());
}

QString cased(const QString &text, const QString &style)
{
    if (style == u"lower"_s)
        return text.toLower();
    if (style == u"upper"_s)
        return text.toUpper();
    if (style == u"title"_s)
        return text::titleCase(text);
    return style == u"capitalize"_s ? text::sentenceCase(text) : text;
}

QVariantMap toMap(const RECT &rect)
{
    return {{u"x"_s, int(rect.left)},
            {u"y"_s, int(rect.top)},
            {u"width"_s, int(rect.right - rect.left)},
            {u"height"_s, int(rect.bottom - rect.top)}};
}

MONITORINFOEXW monitorInfo(HMONITOR monitor)
{
    MONITORINFOEXW info{};
    info.cbSize = sizeof info;
    GetMonitorInfoW(monitor, &info);
    return info;
}

} // namespace

ActiveWindowTracker::ActiveWindowTracker(QObject *parent)
    : QObject(parent)
{
    m_renamed.setSingleShot(true);
    connect(&m_renamed, &QTimer::timeout, this, [this] {
        if (m_window)
            renamed(m_window->open.handle);
    });
    // QML sets the properties one after another when it creates this object
    m_evaluate.setSingleShot(true);
    connect(&m_evaluate, &QTimer::timeout, this, [this] { focused(GetForegroundWindow()); });
    m_evaluate.start(0);
    connect(this, &ActiveWindowTracker::settingsChanged, this, [this] {
        // Update the labels immediately, even if the active window is one that is ignored
        show(m_window);
        m_evaluate.start(0);
    });

    connect(win::ShellHook::instance(), &win::ShellHook::triggered, this, &ActiveWindowTracker::shellMessage);
    win::WindowEvents *events = win::WindowEvents::instance();
    for (const DWORD event :
         {EVENT_SYSTEM_MOVESIZEEND, EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND, EVENT_OBJECT_CLOAKED})
        events->follow(event);
    connect(events, &win::WindowEvents::triggered, this, [this](DWORD event, HWND window) {
        if (event == EVENT_SYSTEM_MOVESIZEEND || event == EVENT_SYSTEM_MINIMIZEEND)
            focused(window);
        // Windows doesn't send an event when the desktop gets the focus. This happens after the last visible window was
        // minimized, or hidden by a window manager or a virtual desktop.
        else if (event == EVENT_SYSTEM_MINIMIZESTART || event == EVENT_OBJECT_CLOAKED)
            gone(window);
    });
    connect(&IconService::instance(), &IconService::changed, this, [this] {
        if (m_window)
            emit windowChanged();
    });
}

QString ActiveWindowTracker::icon() const
{
    return m_window ? IconSource::window(quint64(m_window->open.handle)).url(IconService::instance().revision())
                    : QString();
}

QVariantMap ActiveWindowTracker::window() const
{
    if (!m_window)
        return {};
    const OpenWindow &open = m_window->open;
    const QVariantMap process{
        {u"name"_s, m_window->process}, {u"pid"_s, int(open.processId)}, {u"path"_s, open.program}};
    return {{u"hwnd"_s, open.number()},
            {u"title"_s, m_window->title},
            {u"class_name"_s, open.className},
            {u"process"_s, process},
            {u"app_name"_s, m_window->appName},
            {u"monitor"_s, QString::fromWCharArray(monitorInfo(open.monitor).szDevice)}};
}

void ActiveWindowTracker::toggleLabel()
{
    m_showAlternate = !m_showAlternate;
    emit settingsChanged();
}

QString ActiveWindowTracker::rewritten(const QString &text, const QVariantList &rules)
{
    QString result = text;
    for (const QVariant &value : rules) {
        const QVariantMap rule = value.toMap();
        const QString pattern = rule[u"pattern"_s].toString(), replacement = rule[u"replacement"_s].toString();
        if (pattern.isEmpty() || replacement.isEmpty())
            continue;
        if (const auto replaced = text::replaceMatches(result, pattern, replacement))
            result = cased(*replaced, rule[u"case"_s].toString());
    }
    return result;
}

void ActiveWindowTracker::shellMessage(int code, HWND window)
{
    switch (code) {
    case HSHELL_WINDOWACTIVATED:
    case HSHELL_RUDEAPPACTIVATED:
        focused(window);
        break;
    case HSHELL_REDRAW:
        if (isShown(window))
            renamed(window);
        break;
    case HSHELL_WINDOWDESTROYED:
        gone(window);
        break;
    case HSHELL_MONITORCHANGED:
        // Window managers can move a window to another monitor without changing the focus
        if (m_monitorExclusive && window != nullptr && window == GetForegroundWindow())
            focused(window);
        break;
    default:
        break;
    }
}

void ActiveWindowTracker::focused(HWND window)
{
    if (window == nullptr || !IsWindow(window))
        return;
    const OpenWindow open = OpenWindow::read(window);
    if (open.title.isEmpty() || open.processId == GetCurrentProcessId())
        return;
    if (isNoWindow(open.title)
        || (m_monitorExclusive && !m_screenName.isEmpty() && open.monitor != win::monitorNamed(m_screenName))) {
        show(std::nullopt);
        return;
    }
    // This window was moved or restored in the background
    if (window != GetForegroundWindow())
        return;
    if (isPassedOver(open) || m_ignoreTitles.contains(open.title.trimmed()) || m_ignoreClasses.contains(open.className)
        || m_ignoreProcesses.contains(open.process()))
        return;
    Window shown{open, rewritten(open.title, m_rewrite), rewritten(open.process(), m_rewrite),
                 rewritten(appName(open), m_rewrite)};
    // Count code points, because some characters consist of two UTF-16 units
    if (const QList<uint> letters = shown.title.toUcs4(); m_maxLength > 0 && letters.size() > m_maxLength)
        shown.title = QString::fromUcs4(reinterpret_cast<const char32_t *>(letters.constData()), m_maxLength)
                      + m_ellipsis;
    show(shown);
}

void ActiveWindowTracker::renamed(HWND window)
{
    // For example the progress of a copy operation in File Explorer
    if (m_window->open.className == u"OperationStatusWindow"_s && m_lastRename.isValid()
        && m_lastRename.elapsed() < RENAME_INTERVAL) {
        if (!m_renamed.isActive())
            m_renamed.start(int(RENAME_INTERVAL - m_lastRename.elapsed()));
        return;
    }
    focused(window);
    m_lastRename.start();
}

void ActiveWindowTracker::gone(HWND window)
{
    if (!isShown(window) || GetParent(window) != nullptr)
        return;
    const HWND front = GetForegroundWindow();
    if (front != nullptr && front != window && win::processId(front) != GetCurrentProcessId()
        && !win::windowTitle(front).isEmpty())
        focused(front);
    else
        show(std::nullopt);
}

QString ActiveWindowTracker::appName(const OpenWindow &open)
{
    // The frame window of a UWP app belongs to ApplicationFrameHost.exe, but it carries the ID of the app
    const QString id = open.className == u"ApplicationFrameWindow"_s ? win::windowAppId(open.handle) : QString();
    const QString key = !id.isEmpty() ? id : QString::number(open.processId) + open.program;
    if (const auto known = m_appNames.constFind(key); known != m_appNames.cend())
        return *known;
    QString name;
    if (!id.isEmpty())
        name = win::packagedAppName(id);
    if (name.isEmpty())
        name = win::processAppName(open.processId);
    if (name.isEmpty())
        name = !open.process().isEmpty() ? open.process() : open.title;
    m_appNames.insert(key, name);
    return name;
}

void ActiveWindowTracker::show(const std::optional<Window> &window)
{
    m_window = window;
    m_text = m_noWindowLabel;
    if (m_window) {
        const MONITORINFOEXW monitor = monitorInfo(m_window->open.monitor);
        QVariantMap values = this->window();
        values.insert(u"monitor_hwnd"_s, qint64(m_window->open.monitor));
        values.insert(u"monitor_info"_s, QVariantMap{{u"rect"_s, toMap(monitor.rcMonitor)},
                                                     {u"rect_work_area"_s, toMap(monitor.rcWork)},
                                                     {u"flags"_s, int(monitor.dwFlags)},
                                                     {u"device"_s, QString::fromWCharArray(monitor.szDevice)}});
        const QString &label = m_showAlternate ? m_alternateLabel : m_label;
        m_text = text::format(label, {{u"win"_s, values}}).value_or(label);
    }
    emit windowChanged();
}
