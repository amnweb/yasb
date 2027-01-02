#include "core/background.h"
#include "core/json_file.h"
#include "services/apps/start_apps.h"
#include "services/quick_launch/fuzzy.h"
#include "services/quick_launch/providers/providers.h"
#include "services/quick_launch/search_thread.h"
#include "win/shell/shell.h"
#include "win/shell/shortcut.h"
#include "win/system/process.h"

#include <QDir>
#include <QRegularExpression>
#include <QSet>

namespace {

// Prefixes for entries of the Start menu and Control Panel items. They are also used in the history.
const QString STORE = u"UWP::"_s;
const QString CONTROL_PANEL = u"CPL::"_s;
const QString PROGRAMS = u"\\start menu\\programs\\"_s;

struct App
{
    QString name;
    // The path of a shortcut, UWP::<id> or CPL::<clsid>::<canonical name>
    QString path;
    // Only set for Control Panel items
    QString description;

    bool isStart() const { return path.startsWith(STORE); }
    bool isControlPanel() const { return path.startsWith(CONTROL_PANEL); }
    QString startId() const { return path.sliced(STORE.size()); }
    QString canonicalName() const { return path.section(u"::"_s, 2); }
    // The key in the history
    QString key() const { return name + u"::"_s + path; }
    IconSource icon() const
    {
        if (isStart())
            return IconSource::app(startId());
        if (isControlPanel())
            return IconSource::file(u"shell:::"_s + path.section(u"::"_s, 1, 1));
        return IconSource::file(path);
    }
    bool operator==(const App &) const = default;
};

bool isSkipped(const QString &name)
{
    static const QRegularExpression skipped(u"readme|documentation|license|setup|administrative tools"
                                            "|\\b(uninstall|installer|help)\\b"_s,
                                            QRegularExpression::CaseInsensitiveOption);
    return skipped.match(name).hasMatch();
}

// Returns all shortcuts in the Start menu, followed by the entries of "All apps" and Control Panel items that don't
// have the same name
QList<App> appsOf(const StartContent &start)
{
    QList<App> apps;
    QSet<QString> seen;
    const auto isNew = [&seen](const QString &name) {
        // "LiveCaptions" from a shortcut and "Live captions" from "All apps" are the same app
        const QString key = name.toLower().remove(u' ');
        return !seen.contains(key) && seen.insert(key) != seen.end();
    };
    for (const StartShortcut &shortcut : start.shortcuts) {
        if (!isSkipped(shortcut.name) && isNew(shortcut.name))
            apps.append({shortcut.name, shortcut.path, {}});
    }
    for (const StartApp &app : start.apps) {
        if (!app.name.isEmpty() && !app.id.isEmpty() && !isSkipped(app.name) && isNew(app.name))
            apps.append({app.name, STORE + app.id, {}});
    }
    for (const ControlPanelItem &item : start.controlPanel) {
        if (isNew(item.name))
            apps.append({item.name, CONTROL_PANEL + item.clsid + u"::"_s + item.canonicalName, item.description});
    }
    return apps;
}

// Shortcuts at the top level of the Start menu come before the ones in folders. Both are sorted by name.
bool standsBefore(const App &first, const App &second)
{
    const auto isInFolder = [](const App &app) {
        const qsizetype place = app.path.indexOf(PROGRAMS, 0, Qt::CaseInsensitive);
        return place >= 0 && app.path.indexOf(u'\\', place + PROGRAMS.size()) >= 0;
    };
    const bool firstInFolder = isInFolder(first), secondInFolder = isInFolder(second);
    return firstInFolder != secondInFolder ? secondInFolder : first.name.compare(second.name, Qt::CaseInsensitive) < 0;
}

// Discord, Slack and others use a shortcut to Update.exe --processStart App.exe. The program itself is in the latest
// app-* folder next to it.
QString updatedProgram(const win::Shortcut &shortcut)
{
    static const QRegularExpression started(u"--processStart\\s+\"?([^\"\\s]+)"_s,
                                            QRegularExpression::CaseInsensitiveOption);
    const QFileInfo target(shortcut.target);
    const auto program = started.match(shortcut.arguments);
    if (target.fileName().compare(u"update.exe"_s, Qt::CaseInsensitive) != 0 || !program.hasMatch())
        return {};
    const QDir folder = target.dir();
    const QStringList versions = folder.entryList({u"app-*"_s}, QDir::Dirs, QDir::Name | QDir::Reversed);
    for (const QString &version : versions) {
        const QString path = folder.filePath(version + u'/' + program.captured(1));
        if (QFileInfo(path).isFile())
            return QDir::toNativeSeparators(path);
    }
    return {};
}

// Returns the target of a shortcut. If it isn't a shortcut or the target doesn't exist, the path itself is returned.
QString programOf(const QString &path)
{
    if (!path.endsWith(u".lnk"_s, Qt::CaseInsensitive))
        return path;
    const auto shortcut = win::readShortcut(path);
    if (!shortcut)
        return path;
    if (const QString updated = updatedProgram(*shortcut); !updated.isEmpty())
        return updated;
    return QFileInfo(shortcut->target).isFile() ? shortcut->target : path;
}

QString describeProgram(const QString &path)
{
    QStringList parts{win::fileVersionString(path, u"FileDescription"_s),
                      win::fileVersionString(path, u"CompanyName"_s)};
    parts.removeAll(QString());
    return parts.join(u" - "_s);
}

QString describe(const App &app)
{
    if (app.isControlPanel())
        return app.description.isEmpty() ? u"Control Panel"_s : app.description;
    if (app.isStart()) {
        const QString id = app.startId();
        const QString package = id.contains(u'!') ? win::packageDescription(id.section(u'!', 0, 0)) : QString();
        return package.isEmpty() ? u"Windows App"_s : package;
    }
    const QString program = programOf(app.path);
    if (const QString text = describeProgram(program); !text.isEmpty())
        return text;
    if (const auto shortcut = win::readShortcut(app.path); shortcut && !shortcut->description.isEmpty())
        return shortcut->description;
    if (program != app.path)
        return program;
    // The folder in the Start menu, for example System Tools
    const qsizetype place = app.path.indexOf(PROGRAMS, 0, Qt::CaseInsensitive);
    const QString folder = place < 0 ? QString() : app.path.sliced(place + PROGRAMS.size()).section(u'\\', 0, -2);
    return folder.isEmpty() ? app.path : folder;
}

// Stores how often and when apps were opened with the quick launch, in recent.json
class History
{
public:
    // Shared by all providers. It is only used on the search thread.
    static History &instance()
    {
        static History history;
        return history;
    }

    bool contains(const QString &key) const { return m_apps.contains(key); }
    double lastUsed(const QString &key) const { return m_apps[key][u"last_used"].toDouble(); }
    void add(const App &app)
    {
        QJsonObject entry = m_apps[app.key()].toObject();
        entry[u"name"_s] = app.name;
        entry[u"path"_s] = app.path;
        entry[u"count"_s] = entry[u"count"].toInt() + 1;
        entry[u"last_used"_s] = double(QDateTime::currentMSecsSinceEpoch()) / 1000;
        m_apps[app.key()] = entry;
        writeJson(FILE, m_apps);
    }
    void remove(const QString &key)
    {
        m_apps.remove(key);
        writeJson(FILE, m_apps);
    }
    // Returns a bonus from 0 to 3, so that a frequently used app can be ranked above apps that match up to two levels
    // better
    double boost(const QString &key) const
    {
        if (!contains(key))
            return 0;
        const double hours = (double(QDateTime::currentMSecsSinceEpoch()) / 1000 - lastUsed(key)) / 3600;
        const double recency = hours < 4 ? 1.0 : hours < 24 ? 0.8 : hours < 7 * 24 ? 0.6 : 0.4;
        return std::min(m_apps[key][u"count"].toInt() * recency * 1.5, 3.0);
    }

private:
    const QString FILE = paths::appData(u"services/quick_launch/recent.json"_s);
    QJsonObject m_apps = readJson(FILE);
};

class Apps : public Provider
{
public:
    explicit Apps(const ProviderSettings &settings)
        : Provider(settings)
    {
        StartApps *start = background::ask([] { return &StartApps::instance(); });
        connect(start, &StartApps::changed, this, &Apps::readApps);
        readApps();
    }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        const QList<App> found = text.isEmpty() ? allApps() : matchingApps(text);
        QList<SearchResult> results;
        for (const App &app : found.mid(0, maxResults())) {
            results.append({.title = app.name,
                            .description = m_descriptions.value(app.path),
                            .iconSource = app.icon(),
                            .path = app.isStart() || app.isControlPanel() ? QString() : app.path,
                            .data = {{u"path"_s, app.path}},
                            .actions = actionsOf(app)});
        }
        return results;
    }

    Outcome open(const SearchResult &result) override
    {
        const App app = appOf(result);
        if (app.isStart())
            win::shellOpen(u"shell:AppsFolder\\"_s + app.startId());
        else if (app.isControlPanel())
            win::shellOpen(u"control.exe"_s, u"/name "_s + app.canonicalName());
        else
            win::shellOpen(app.path);
        History::instance().add(app);
        return Close;
    }

    Outcome runAction(const QString &action, const SearchResult &result) override
    {
        const App app = appOf(result);
        if (action == u"run_as_admin" || action == u"run_as_diff_user") {
            const auto run = action == u"run_as_admin" ? win::runAsAdmin : win::runAsOtherUser;
            if (app.isStart())
                run(u"shell:AppsFolder\\"_s + app.startId(), {});
            else if (app.isControlPanel())
                run(u"control.exe"_s, u"/name "_s + app.canonicalName());
            else
                run(app.path, {});
            History::instance().add(app);
            return Close;
        }
        if (action == u"open_file_location") {
            win::showInExplorer(programOf(app.path));
            return Close;
        }
        if (action == u"uninstall") {
            win::shellOpen(u"ms-settings:appsfeatures"_s);
            return Close;
        }
        if (action == u"remove_from_recent") {
            History::instance().remove(app.key());
            return Refresh;
        }
        if (action == u"copy_app_id")
            copy(app.startId());
        else if (action == u"copy_canonical_name")
            copy(app.canonicalName());
        else if (action == u"copy_path")
            copy(programOf(app.path));
        return Stay;
    }

private:
    static App appOf(const SearchResult &result) { return {result.title, result.data[u"path"_s].toString(), {}}; }

    static QList<MenuAction> actionsOf(const App &app)
    {
        const bool isShortcut = !app.isStart() && !app.isControlPanel();
        QList<MenuAction> actions{{u"run_as_admin"_s, u"Run as administrator"_s}};
        if (isShortcut)
            actions << MenuAction{u"run_as_diff_user"_s, u"Run as different user"_s}
                    << MenuAction{u"open_file_location"_s, u"Open file location"_s}
                    << MenuAction{u"copy_path"_s, u"Copy path"_s};
        else if (app.isStart())
            actions << MenuAction{u"copy_app_id"_s, u"Copy App ID"_s};
        else
            actions << MenuAction{u"copy_canonical_name"_s, u"Copy canonical name"_s};
        if (History::instance().contains(app.key()))
            actions << MenuAction{
                .id = u"remove_from_recent"_s, .label = u"Remove from recent"_s, .separatorBefore = true};
        if (!app.isControlPanel())
            actions << MenuAction{.id = u"uninstall"_s, .label = u"Uninstall"_s, .separatorBefore = true};
        return actions;
    }

    void readApps()
    {
        const QList<App> apps = appsOf(background::ask([] { return StartApps::instance().content(); }));
        if (apps == m_apps)
            return;
        m_apps = apps;
        std::ranges::stable_sort(m_apps, standsBefore);
        emit changed();
        if (!option(u"show_description"_s, true))
            return;
        // This reads hundreds of files, so do it on a background thread
        background::start([apps, provider = QPointer(this)] {
            QHash<QString, QString> descriptions;
            for (const App &app : apps)
                descriptions.insert(app.path, describe(app));
            onSearchThread([descriptions, apps, provider] {
                if (provider && descriptions != provider->m_descriptions) {
                    provider->m_descriptions = descriptions;
                    emit provider->changed();
                }
            });
        });
    }

    bool showsRecent() const { return option(u"show_recent"_s, true); }

    // Recently opened apps come first
    QList<App> allApps() const
    {
        if (!showsRecent())
            return m_apps;
        const History &history = History::instance();
        QList<App> recent, others;
        for (const App &app : m_apps)
            (history.contains(app.key()) ? recent : others).append(app);
        std::ranges::stable_sort(recent, std::greater(), [&](const App &app) { return history.lastUsed(app.key()); });
        return recent.mid(0, option(u"max_recent"_s, 10)) + others;
    }

    QList<App> matchingApps(const QString &text) const
    {
        QList<std::pair<double, App>> found;
        for (const App &app : m_apps) {
            std::optional<double> score = fuzzyScore(text, app.name);
            if (!score && app.isStart()) {
                // Also search in the package name, for example Windows Terminal in
                // Microsoft.WindowsTerminal_8wekyb3d8bbwe!App. This is rated higher than a word in the name, but lower
                // than the start of the name.
                const QString package = app.startId().section(u'!', 0, 0).section(u'_', 0, 0).section(u'.', -1);
                if (const auto packageScore = fuzzyScore(text, splitCamelCase(package)))
                    score = std::min(double(*packageScore), 3.5);
            }
            if (!score)
                continue;
            // Weak matches get no bonus
            if (*score >= 3 && showsRecent())
                *score += History::instance().boost(app.key());
            found.append({*score, app});
        }
        std::ranges::stable_sort(found, std::greater(), &std::pair<double, App>::first);
        QList<App> apps;
        for (const auto &[score, app] : std::as_const(found))
            apps.append(app);
        return apps;
    }

    QList<App> m_apps;
    // The key is the path
    QHash<QString, QString> m_descriptions;
};

} // namespace

Provider *makeApps(const ProviderSettings &settings)
{
    return new Apps(settings);
}
