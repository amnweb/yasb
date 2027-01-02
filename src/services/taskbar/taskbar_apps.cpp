#include "services/taskbar/taskbar_apps.h"

#include "core/background.h"
#include "icons/icon_service.h"
#include "services/recycle_bin/recycle_bin_monitor.h"
#include "services/windows/app_id.h"
#include "win/shell/shell.h"
#include "win/window/composition.h"
#include "win/window/desktop.h"
#include "win/window/peek.h"
#include "win/window/window_actions.h"

#include <QTimer>
#include <QWindow>

namespace {

// How long to wait for a new jump list, in ms, before the menu opens with the last known one
constexpr int MENU_WAIT = 300;

} // namespace

TaskbarApps::TaskbarApps(QObject *parent)
    : TaskbarApps(JumpList::read, parent)
{
}

TaskbarApps::TaskbarApps(const ReadJumpList &read, QObject *parent)
    : QObject(parent)
    , m_read(read)
    , m_tracker(WindowTracker::instance())
    , m_pins(TaskbarPins::instance())
{
    connect(m_tracker, &WindowTracker::changed, this, &TaskbarApps::publish);
    connect(m_pins, &TaskbarPins::changed, this, &TaskbarApps::publish);
    connect(&IconService::instance(), &IconService::changed, this, &TaskbarApps::publish);
    publish();
}

int TaskbarApps::iconRevision() const
{
    return IconService::instance().revision();
}

bool TaskbarApps::peekAvailable() const
{
    return win::canPeek();
}

bool TaskbarApps::shows(const OpenWindow &window, HMONITOR monitor) const
{
    const QString process = window.process();
    return !window.title.trimmed().isEmpty() && !process.isEmpty() && !m_ignoreTitles.contains(window.title)
           && !m_ignoreClasses.contains(window.className) && !m_ignoreProcesses.contains(process)
           && (window.canMinimize || !m_strictFiltering) && !(window.cloaked && m_onlyVisible)
           && (monitor == nullptr || window.monitor == monitor);
}

void TaskbarApps::publish()
{
    struct App
    {
        QString id;
        QString name;
        bool pinned;
        QString icon;
        QVariantList windows;
    };
    const int revision = iconRevision();
    QList<App> apps;
    for (const QString &id : m_pins->ids())
        apps.append({id, m_pins->pin(id).title, true, m_pins->icon(id).url(revision), {}});

    const HMONITOR monitor = win::monitorNamed(m_screenName);
    for (const OpenWindow &window : m_tracker->windows()) {
        if (!shows(window, monitor))
            continue;
        const QVariantMap entry = window.toMap(revision);
        auto app = std::ranges::find(apps, window.appId, &App::id);
        if (app == apps.end())
            app = apps.insert(apps.size(), {window.appId, {}, false, entry[u"icon"_s].toString(), {}});
        app->windows.append(entry);
    }

    QVariantList published;
    for (const App &app : std::as_const(apps))
        published.append(QVariantMap{{u"id"_s, app.id},
                                     {u"name"_s, app.name},
                                     {u"pinned"_s, app.pinned},
                                     {u"icon"_s, app.icon},
                                     {u"windows"_s, app.windows}});
    if (published != m_apps) {
        m_apps = published;
        emit appsChanged();
    }
}

void TaskbarApps::activate(int hwnd)
{
    const HWND window = OpenWindow::handleOf(hwnd);
    if (!IsWindow(window))
        return;
    const HWND owner = win::ownerWindow(window);
    if (IsIconic(owner)) {
        win::restoreWindow(owner);
        win::bringToFront(owner);
        // Some apps only accept the focus after they have been restored
        QTimer::singleShot(0, this, [target = win::activeWindowOf(owner)] { win::bringToFront(target); });
        return;
    }
    const OpenWindow *known = m_tracker->find(owner);
    if ((known != nullptr && known->active) || win::isInFront(owner)) {
        if (win::canMinimize(window))
            win::minimizeWindow(owner);
    } else {
        win::showWindow(owner);
        win::bringToFront(owner);
    }
}

void TaskbarApps::focus(int hwnd)
{
    const HWND window = OpenWindow::handleOf(hwnd);
    if (!IsWindow(window))
        return;
    const HWND owner = win::ownerWindow(window);
    if (IsIconic(owner))
        win::restoreWindow(owner);
    win::bringToFront(win::activeWindowOf(owner));
}

void TaskbarApps::close(int hwnd)
{
    if (IsWindow(OpenWindow::handleOf(hwnd)))
        win::closeWindow(OpenWindow::handleOf(hwnd));
}

void TaskbarApps::launch(const QString &appId, const QString &arguments)
{
    // Ignore further clicks while the app is being looked up, or it would open several times
    if (m_opening.contains(appId))
        return;
    m_opening.insert(appId);
    background::run(
        this, [appId, pin = m_pins->pin(appId), arguments] { return TaskbarPins::Command::of(appId, pin, arguments); },
        [this, appId](const TaskbarPins::Command &command, const QString &) {
            m_opening.remove(appId);
            if (!command.target.isEmpty())
                win::shellOpen(command.target, command.arguments, command.directory);
            else if (AppId::parse(appId).kind != AppId::Unknown)
                qWarning().noquote() << "Could not open" << appId << "- its program is gone";
        },
        u"Could not look for the app's program"_s, COINIT_APARTMENTTHREADED);
}

void TaskbarApps::pin(const QString &appId, int index)
{
    if (const OpenWindow *window = m_tracker->findApp(appId))
        m_pins->add(OpenWindow(*window), index);
}

void TaskbarApps::unpin(const QString &appId)
{
    m_pins->remove(appId);
}

QVariantMap TaskbarApps::jumpList(const QString &appId)
{
    startReading(appId);
    return knownJumpList(appId);
}

QVariantMap TaskbarApps::knownJumpList(const QString &appId) const
{
    const JumpList known = m_jumpLists.value(appId);
    QString name = m_pins->contains(appId) ? m_pins->pin(appId).title : known.name;
    if (const OpenWindow *window = m_tracker->findApp(appId); name.isEmpty() && window != nullptr)
        name = window->title;
    QVariantList items = known.items;
    if (AppId::parse(appId).isRecycleBin()) {
        const RecycleBinMonitor::Contents &contents = RecycleBinMonitor::instance().contents();
        items = JumpList::ofRecycleBin(contents.items, contents.bytes);
    }
    return {{u"name"_s, name}, {u"items"_s, items}};
}

void TaskbarApps::readJumpList(const QString &appId)
{
    m_awaited.insert(appId);
    startReading(appId);
    QTimer::singleShot(MENU_WAIT, this, [this, appId] {
        if (m_awaited.remove(appId))
            emit jumpListRead(appId, knownJumpList(appId));
    });
}

void TaskbarApps::startReading(const QString &appId)
{
    // Only one read per app, so reads don't pile up while Explorer hangs
    if (m_reading.contains(appId))
        return;
    m_reading.insert(appId);
    const OpenWindow *window = m_tracker->findApp(appId);
    const auto unpinned = window != nullptr && !m_pins->contains(appId) ? std::optional(*window) : std::nullopt;
    background::run(
        this, [read = m_read, appId, unpinned, revision = iconRevision()] { return read(appId, unpinned, revision); },
        [this, appId](const JumpList &jumpList, const QString &error) {
            m_reading.remove(appId);
            if (error.isEmpty())
                m_jumpLists.insert(appId, jumpList);
            if (m_awaited.remove(appId))
                emit jumpListRead(appId, knownJumpList(appId));
        },
        u"Could not read what an app offers in its menu"_s, COINIT_APARTMENTTHREADED);
}

void TaskbarApps::peek(int hwnd, const QVariantList &keep)
{
    HWND under = nullptr;
    for (const QVariant &value : keep) {
        auto *window = qobject_cast<QWindow *>(value.value<QObject *>());
        if (window == nullptr)
            continue;
        QList<HWND> surfaces{reinterpret_cast<HWND>(window->winId())};
        for (const auto *backdrop : window->findChildren<win::BackdropWindow *>(Qt::FindDirectChildrenOnly))
            surfaces.append(backdrop->handle());
        // The window has to be below the blur of the preview, which is behind the preview itself
        if (under == nullptr)
            under = surfaces.last();
        if (hwnd != 0) {
            for (const HWND surface : std::as_const(surfaces))
                win::keepInPeek(surface);
        }
    }
    win::peek(OpenWindow::handleOf(hwnd), under);
}

void TaskbarApps::emptyRecycleBin()
{
    RecycleBinMonitor::empty();
}

void TaskbarApps::move(const QString &appId, int index)
{
    m_pins->move(appId, index);
}
