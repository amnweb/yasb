#include "services/launchpad/launchpad_apps.h"

#include "icons/icon_service.h"
#include "win/shell/shell.h"
#include "win/window/window_actions.h"

#include <QWindow>

LaunchpadApps::LaunchpadApps(QObject *parent)
    : QObject(parent)
{
    connect(&IconService::instance(), &IconService::changed, this, &LaunchpadApps::iconsChanged);
    connect(&StartApps::instance(), &StartApps::changed, this, &LaunchpadApps::update);
    update();
}

int LaunchpadApps::iconRevision() const
{
    return IconService::instance().revision();
}

void LaunchpadApps::launch(const QString &appId)
{
    win::shellOpen(u"shell:AppsFolder\\"_s + appId);
}

QStringList LaunchpadApps::actions(const QString &appId)
{
    const QString target = m_desktopApps.value(appId).target;
    if (target.endsWith(u".exe"_s, Qt::CaseInsensitive) && target.contains(u":\\"_s))
        return {u"run_as_admin"_s, u"open_file_location"_s, u"uninstall"_s};
    return {u"uninstall"_s};
}

std::optional<LaunchpadApps::Command> LaunchpadApps::commandOf(const QString &appId, const QString &action)
{
    if (!actions(appId).contains(action))
        return std::nullopt;
    const StartApp app = m_desktopApps.value(appId);
    if (action == u"run_as_admin")
        return Command{app.target, app.arguments, true};
    if (action == u"open_file_location")
        return Command{u"explorer.exe"_s, u"/select,\"%1\""_s.arg(app.target)};
    return Command{u"ms-settings:appsfeatures"_s, {}};
}

void LaunchpadApps::run(const QString &appId, const QString &action)
{
    const auto command = commandOf(appId, action);
    if (!command)
        return;
    if (command->asAdmin)
        win::runAsAdmin(command->target, command->parameters);
    else
        win::shellOpen(command->target, command->parameters);
}

void LaunchpadApps::takeFocus(QWindow *window)
{
    if (window != nullptr)
        win::takeFocus(reinterpret_cast<HWND>(window->winId()));
}

bool LaunchpadApps::isApp(const StartApp &entry)
{
    if (entry.isPackaged())
        return true;
    const QString program = (entry.target.isEmpty() ? entry.id : entry.target).toLower();
    if (program.startsWith(u"http://"_s) || program.startsWith(u"https://"_s) || program.endsWith(u".url"_s))
        return false;
    // A part of the shell such as File Explorer, or an ID without a file
    if (program.startsWith(u"::{"_s) || !program.contains(u'\\'))
        return true;
    const QString file = program.section(u'\\', -1);
    if (!file.endsWith(u".exe"_s) || file.startsWith(u"unins"_s)
        || entry.name.startsWith(u"uninstall"_s, Qt::CaseInsensitive))
        return false;
    if (file == u"msiexec.exe" && entry.arguments.contains(u"/x"_s, Qt::CaseInsensitive))
        return false;
    // explorer.exe with a path opens a folder
    return file != u"explorer.exe" || entry.arguments.isEmpty();
}

void LaunchpadApps::update()
{
    // Wait until the apps have been loaded. Otherwise all of them would count as uninstalled and the saved order would
    // be lost.
    if (!StartApps::instance().isLoaded())
        return;
    QVariantList apps;
    QStringList ids;
    m_desktopApps.clear();
    for (const StartApp &app : StartApps::instance().content().apps) {
        if (app.name.isEmpty() || app.id.isEmpty() || !isApp(app))
            continue;
        ids.append(app.id);
        const QString target = app.target.isEmpty() ? app.id : app.target;
        if (!app.isPackaged())
            m_desktopApps[app.id] = {app.id, app.name, target, app.arguments};
        apps.append(QVariantMap{{u"id"_s, app.id},
                                {u"name"_s, app.name},
                                {u"kind"_s, app.isPackaged() ? u"store"_s : u"desktop"_s},
                                {u"target"_s, target},
                                {u"arguments"_s, app.arguments},
                                {u"icon"_s, IconSource::app(app.id).url(0)}});
    }
    if (apps != m_apps) {
        m_apps = apps;
        emit appsChanged();
    }
    LaunchpadLayout::instance().sync(ids);
    if (std::exchange(m_loading, false))
        emit loadingChanged();
}
