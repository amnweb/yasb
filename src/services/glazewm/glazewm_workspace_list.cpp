#include "services/glazewm/glazewm_workspace_list.h"

#include "icons/icon_service.h"
#include "services/windows/window_icons.h"
#include "win/window/desktop.h"

#include <QJsonArray>
#include <QRegularExpression>

namespace {

void readWindows(const QJsonValue &parent, QList<WorkspaceWindow> &windows)
{
    for (const QJsonValue &child : parent[u"children"_s].toArray()) {
        const QString type = child[u"type"_s].toString();
        if (type == u"window"_s) {
            const QString title = child[u"title"_s].toString();
            windows.append({child[u"handle"_s].toInteger(),
                            title.isEmpty() ? child[u"processName"_s].toString() : title,
                            child[u"state"_s][u"type"_s].toString() == u"floating"_s});
        } else if (type == u"split"_s) {
            readWindows(child, windows);
        }
    }
}

} // namespace

GlazewmWorkspaceList::GlazewmWorkspaceList(QObject *parent)
    : GlazewmConnection(u"workspace_activated workspace_deactivated workspace_updated focus_changed "
                        "focused_container_moved window_managed window_unmanaged monitor_added monitor_removed "
                        "monitor_updated user_config_changed"_s,
                        u"query monitors"_s, parent)
{
    connect(this, &GlazewmWorkspaceList::settingsChanged, this, &GlazewmWorkspaceList::publish);
    connect(&IconService::instance(), &IconService::changed, this, &GlazewmWorkspaceList::publish);
}

void GlazewmWorkspaceList::activateWorkspace(const QString &name)
{
    command(u"focus --workspace "_s + name);
}

void GlazewmWorkspaceList::switchWorkspace(int delta)
{
    if (delta != 0)
        command(u"focus --%1-active-workspace%2"_s.arg(delta > 0 ? u"prev"_s : u"next"_s,
                                                       m_monitorExclusive ? u"-on-monitor"_s : QString()));
}

bool GlazewmWorkspaceList::isBefore(const QString &name, const QString &other)
{
    static const QRegularExpression part(uR"(\d+|\D+)"_s);
    auto one = part.globalMatch(name), two = part.globalMatch(other);
    while (one.hasNext() && two.hasNext()) {
        const QString a = one.next().captured().toLower(), b = two.next().captured().toLower();
        if (a == b)
            continue;
        if (!a.front().isDigit() || !b.front().isDigit())
            return a < b;
        const double left = a.toDouble(), right = b.toDouble();
        // Numbers with leading zeros such as 02 and 2 are equal
        if (left != right)
            return left < right;
    }
    return !one.hasNext() && two.hasNext();
}

void GlazewmWorkspaceList::read(const QJsonObject &answer)
{
    m_answer = answer;
    publish();
}

bool GlazewmWorkspaceList::showsIcons(const QString &status) const
{
    if (const QVariant focused = m_appIcons[u"enabledFocused"_s]; status.startsWith(u"focused_"_s) && !focused.isNull())
        return focused.toBool();
    const bool shown = status.startsWith(u"focused_"_s) || status.startsWith(u"active_"_s);
    return m_appIcons[shown ? u"enabledActive"_s : u"enabledPopulated"_s].toBool();
}

void GlazewmWorkspaceList::publish()
{
    const HMONITOR own = win::barMonitor(m_screenName);
    QVariantList workspaces;
    for (const QJsonValue &monitor : m_answer[u"monitors"_s].toArray()) {
        const qint64 handle = monitor[u"handle"_s].toInteger();
        if (handle == 0 || (m_monitorExclusive && reinterpret_cast<HMONITOR>(handle) != own))
            continue;
        for (const QJsonValue &workspace : monitor[u"children"_s].toArray()) {
            if (workspace[u"type"_s].toString() != u"workspace"_s)
                continue;
            QList<WorkspaceWindow> windows;
            readWindows(workspace, windows);
            const bool focused = workspace[u"hasFocus"_s].toBool(), displayed = workspace[u"isDisplayed"_s].toBool();
            const QString prefix = focused ? u"focused_"_s : m_monitorExclusive && displayed ? u"active_"_s : QString();
            const QString status = prefix + (windows.isEmpty() ? u"empty"_s : u"populated"_s);
            workspaces.append(
                QVariantMap{{u"name"_s, workspace[u"name"_s].toString()},
                            {u"displayName"_s, workspace[u"displayName"_s].toString()},
                            {u"focused"_s, focused},
                            {u"displayed"_s, displayed},
                            {u"windowCount"_s, int(windows.size())},
                            {u"status"_s, status},
                            {u"icons"_s, showsIcons(status) ? windowIcons(windows, m_appIcons) : QVariantList()}});
        }
    }
    std::ranges::stable_sort(workspaces, isBefore,
                             [](const QVariant &workspace) { return workspace.toMap()[u"name"_s].toString(); });
    if (workspaces != m_workspaces) {
        m_workspaces = workspaces;
        emit dataChanged();
    }
}
