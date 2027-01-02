#include "services/komorebi/komorebi_workspaces_model.h"

#include "icons/icon_service.h"
#include "services/common/shared.h"
#include "services/komorebi/komorebi_feed.h"
#include "services/windows/window_icons.h"
#include "win/window/desktop.h"

#include <QJsonArray>
#include <QSet>

namespace {

// Includes tiled, monocle, maximized and floating windows
QList<WorkspaceWindow> windowsOf(const QJsonValue &workspace)
{
    QList<WorkspaceWindow> windows;
    QSet<qint64> known;
    const auto add = [&](const QJsonValue &window, bool floating) {
        const qint64 handle = window[u"hwnd"_s].toInteger();
        if (handle == 0 || known.contains(handle))
            return;
        known.insert(handle);
        const QString title = window[u"title"_s].toString();
        windows.append({handle, title.isEmpty() ? window[u"exe"_s].toString() : title, floating});
    };
    const auto addContainer = [&](const QJsonValue &container) {
        for (const QJsonValue &window : container[u"windows"_s][u"elements"_s].toArray())
            add(window, false);
    };
    for (const QJsonValue &container : workspace[u"containers"_s][u"elements"_s].toArray())
        addContainer(container);
    addContainer(workspace[u"monocle_container"_s]);
    add(workspace[u"maximized_window"_s], false);
    // Older versions use a list
    const QJsonValue floating = workspace[u"floating_windows"_s];
    for (const QJsonValue &window : (floating.isArray() ? floating : floating[u"elements"_s]).toArray())
        add(window, true);
    return windows;
}

// The layout is stored as {"Default": "BSP"} or {"Custom": ...}
QString layoutOf(const QJsonValue &workspace)
{
    const QJsonObject layout = workspace[u"layout"_s].toObject();
    if (const QJsonValue name = layout[u"Default"_s]; name.isString())
        return name.toString();
    return layout.isEmpty() ? QString() : layout.begin().key();
}

} // namespace

KomorebiWorkspacesModel::KomorebiWorkspacesModel(QObject *parent)
    : QObject(parent)
    , m_feed(sharedFor<KomorebiFeed>(0))
{
    connect(m_feed.get(), &KomorebiFeed::changed, this, &KomorebiWorkspacesModel::publish);
    connect(this, &KomorebiWorkspacesModel::settingsChanged, this, &KomorebiWorkspacesModel::publish);
    connect(&IconService::instance(), &IconService::changed, this, &KomorebiWorkspacesModel::publish);
    publish();
}

void KomorebiWorkspacesModel::activateWorkspace(int index)
{
    if (m_data.monitor >= 0 && index >= 0 && index < m_data.workspaces.size())
        m_feed->focus(m_data.monitor, index);
}

void KomorebiWorkspacesModel::switchWorkspace(int delta)
{
    const auto count = int(m_data.workspaces.size());
    for (int index = 0; delta != 0 && index < count; ++index) {
        if (m_data.workspaces[index].toMap()[u"active"_s].toBool()) {
            activateWorkspace((index + (delta > 0 ? count - 1 : 1)) % count);
            return;
        }
    }
}

void KomorebiWorkspacesModel::publish()
{
    if (Data data = read(); data != m_data) {
        m_data = std::move(data);
        emit dataChanged();
    }
}

KomorebiWorkspacesModel::Data KomorebiWorkspacesModel::read() const
{
    if (!m_feed->state())
        return {};
    const QJsonObject &state = *m_feed->state();
    Data data{.connected = true,
              .floatOverride = state[u"float_override"_s].toBool(),
              .paused = state[u"is_paused"_s].toBool()};
    const auto own = qint64(win::barMonitor(m_screenName));
    const QJsonArray monitors = state[u"monitors"_s][u"elements"_s].toArray();
    const auto monitor = std::ranges::find_if(
        monitors, [own](const QJsonValue &value) { return value[u"id"_s].toInteger() == own; });
    if (own == 0 || monitor == monitors.end())
        return data;
    data.monitor = int(monitor - monitors.begin());

    const QJsonValue workspaces = (*monitor)[u"workspaces"_s];
    const int active = workspaces[u"focused"_s].toInt(-1);
    const bool focused = state[u"monitors"_s][u"focused"_s].toInt(-1) == data.monitor;
    for (const QJsonValue &workspace : workspaces[u"elements"_s].toArray()) {
        const auto index = int(data.workspaces.size());
        const QList<WorkspaceWindow> windows = windowsOf(workspace);
        const bool icons = m_appIcons[index == active ? u"enabledActive"_s : u"enabledPopulated"_s].toBool();
        data.workspaces.append(QVariantMap{{u"index"_s, index},
                                           {u"name"_s, workspace[u"name"_s].toString()},
                                           {u"active"_s, index == active},
                                           {u"focused"_s, index == active && focused},
                                           {u"populated"_s, !windows.isEmpty()},
                                           {u"windowCount"_s, int(windows.size())},
                                           {u"layout"_s, layoutOf(workspace)},
                                           {u"layer"_s, workspace[u"layer"_s].toString()},
                                           {u"tile"_s, workspace[u"tile"_s].toBool(true)},
                                           {u"monocle"_s, workspace[u"monocle_container"_s].isObject()},
                                           {u"maximized"_s, workspace[u"maximized_window"_s].isObject()},
                                           {u"icons"_s, icons ? windowIcons(windows, m_appIcons) : QVariantList()}});
    }
    return data;
}
