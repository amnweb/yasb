#include "cli/addons.h"

#include "addons/addon_settings.h"
#include "addons/installer.h"
#include "addons/repository.h"
#include "addons/settings_copy.h"
#include "cli/console.h"
#include "config/widget_files.h"
#include "core/files.h"
#include "core/paths.h"

#include <QDir>
#include <QFileInfo>
#include <QLoggingCategory>

using addons::Repository;
using background::Failure;

namespace {

constexpr int FAILED = 1;

// Blocks Ctrl+C during its lifetime, because stopping yasbc now could leave the user's config incomplete
class Uninterrupted
{
public:
    Uninterrupted() { SetConsoleCtrlHandler(nullptr, TRUE); }
    ~Uninterrupted() { SetConsoleCtrlHandler(nullptr, FALSE); }
    Q_DISABLE_COPY_MOVE(Uninterrupted)
};

QString native(const QString &path)
{
    return QDir::toNativeSeparators(path);
}

QString configFile()
{
    return QFileInfo(paths::configFile()).fileName();
}

QString versionText(const QJsonObject &data)
{
    const auto version = addons::versionIn(data);
    return version ? QString::number(*version) : u"-"_s;
}

QString issueUrl(const QJsonObject &release)
{
    if (!release.contains(u"issue"_s))
        return {};
    return u"%1/issues/%2"_s.arg(QLatin1StringView(addons::REPOSITORY_URL), release[u"issue"_s].toVariant().toString());
}

class Commands
{
public:
    Commands(addons::Installer &installer, const cli::Terminal &terminal)
        : m_installer(installer)
        , m_repository(installer.repository())
        , m_terminal(terminal)
    {
    }

    int install(const QString &name, std::optional<int> version = {}, bool full = false, bool force = false)
    {
        const bool isLink = name.contains(u'/'), isBuiltin = !isLink && !name.contains(u'.');
        if (full && !isBuiltin)
            return fail(u"--full is only for YASB's own widgets."_s);
        if (version && (isBuiltin || isLink))
            return fail(u"--version is only for addons from %1."_s.arg(addons::repositoryName()));
        if (isLink)
            return installLink(addons::cleanLink(name), force);
        return isBuiltin ? installBuiltin(name, full, force) : installAddon(name, version, force);
    }

    int search(const QString &text)
    {
        const auto matches = [&](const QStringList &fields) {
            return std::ranges::any_of(fields,
                                       [&](const QString &field) { return field.contains(text, Qt::CaseInsensitive); });
        };
        const auto byName = [](const QStringList &row) { return row.first().toCaseFolded(); };
        QList<QStringList> rows, found;
        for (const QVariant &value : widgets::builtinManifests()) {
            const QVariantMap widget = value.toMap();
            const QString id = widget[u"id"_s].toString(), title = widget[u"title"_s].toString();
            if (matches({id, title, widget[u"description"_s].toString(), u"widget"_s, u"YASB"_s}))
                rows.append({title, id, u"widget"_s, widget[u"version"_s].toString(), u"YASB"_s});
        }
        std::ranges::stable_sort(rows, {}, byName);
        QString problem;
        try {
            const QMap<QString, QJsonObject> index = m_repository.index();
            for (const QJsonObject &entry : index) {
                const QString id = entry[u"id"_s].toString(), title = entry[u"title"_s].toString();
                const QString type = entry[u"type"_s].toString();
                if (Repository::enabledVersions(entry).isEmpty()
                    || !matches({id, title, entry[u"description"_s].toString(), entry[u"author"_s].toString(), type}))
                    continue;
                found.append({title, id, type, versionText(Repository::release(entry)), addons::repositoryName()});
            }
        } catch (const Failure &failure) {
            problem = failure.text;
        }
        std::ranges::stable_sort(found, {}, byName);
        rows += found;
        if (!rows.isEmpty()) {
            printTable({u"Name"_s, u"Id"_s, u"Type"_s, u"Version"_s, u"Source"_s}, rows);
            print(u"\n%1 found. Run 'yasbc addons show <id>' for more about one, or 'yasbc addons install <id>' to "
                  "install it."_s.arg(rows.size()));
        } else if (problem.isEmpty()) {
            print(u"No widgets or addons match '%1'."_s.arg(text));
        }
        return problem.isEmpty() ? 0 : fail(u"Could not search %1: %2"_s.arg(addons::repositoryName(), problem));
    }

    int show(const QString &name, bool onlyVersions)
    {
        const bool isAddon = name.contains(u'.');
        QJsonObject entry;
        QList<QJsonObject> releases;
        if (isAddon) {
            try {
                entry = m_repository.index().value(name.toLower());
            } catch (const Failure &failure) {
                return fail(u"Could not read %1: %2"_s.arg(addons::repositoryName(), failure.text));
            }
            if (entry.isEmpty())
                return fail(u"%1 has no addon '%2'. Run 'yasbc addons search <text>' to look for one."_s.arg(
                    addons::repositoryName(), name));
            releases = Repository::enabledVersions(entry);
            std::ranges::sort(releases, std::ranges::greater(), addons::versionIn);
        } else {
            entry = builtin(name);
            if (entry.isEmpty())
                return noWidget(name);
            releases = {entry};
        }
        const QString id = entry[u"id"_s].toString();
        print(u"Found "_s + colored(u"%1 [%2]"_s.arg(entry[u"title"_s].toString(), id), u"96"_s));
        if (onlyVersions) {
            QList<QStringList> rows;
            for (const QJsonObject &release : releases)
                rows.append({versionText(release)});
            printTable({u"Version"_s}, rows);
            return 0;
        }
        const QJsonObject newest = releases.value(0);
        QString notes;
        // Only updates have release notes
        if (isAddon && !newest.isEmpty() && addons::versionIn(newest) > entry[u"versions"_s][0][u"version"_s].toInt()) {
            try {
                notes = QString::fromUtf8(m_repository.file(u"%1/%2/changes.txt"_s.arg(Repository::folderOf(entry),
                                                                                       versionText(newest))))
                            .trimmed();
            } catch (const Failure &) {
                // There is more to show than the notes
            }
        }
        QString installed;
        for (const addons::Installed &addon : addons::installed()) {
            if (addon.id.compare(id, Qt::CaseInsensitive) == 0)
                installed = versionText(addons::manifestIn(addon.folder).value_or(QJsonObject()));
        }
        const auto field = [&](const QString &label, const QString &value) {
            if (!value.isEmpty())
                print(colored(label + u':', u"1"_s) + u' ' + value);
        };
        field(u"Version"_s, newest[u"version"_s].toVariant().toString());
        field(u"Author"_s, entry[u"author"_s].toString(u"YASB"_s));
        field(u"Type"_s, entry[u"type"_s].toString(u"widget"_s));
        field(u"Description"_s, entry[u"description"_s].toString());
        field(u"Homepage"_s, entry[u"homepage"_s].toString());
        if (isAddon)
            field(u"Source Url"_s,
                  u"%1/tree/main/%2"_s.arg(QLatin1StringView(addons::REPOSITORY_URL), Repository::folderOf(entry)));
        field(u"Released"_s, newest[u"released"_s].toString());
        field(u"Installed"_s, installed);
        field(u"Disabled"_s, entry[u"disabled"_s].toString());
        field(u"Known Problems"_s, issueUrl(newest));
        if (!notes.isEmpty()) {
            print(colored(u"Release Notes:"_s, u"1"_s));
            for (const QString &line : notes.split(u'\n'))
                print(line.trimmed().isEmpty() ? QString() : u"  "_s + line);
        }
        field(u"Release Notes Url"_s, newest[u"releaseNotesUrl"_s].toString());
        return 0;
    }

    int update(const QString &name, bool all)
    {
        if (!name.isEmpty() && all)
            return fail(u"Name a widget or use --all, not both."_s);
        QList<addons::Installed> installed = addons::installed();
        if (!name.isEmpty()) {
            installed.removeIf(
                [&](const addons::Installed &addon) { return addon.id.compare(name, Qt::CaseInsensitive) != 0; });
            if (installed.isEmpty())
                return fail(
                    u"No widget, theme, layout or config named '%1' in %2"_s.arg(name, native(paths::configDir())));
        }
        QList<Update> updates;
        bool failed = false, said = false;
        for (const addons::Installed &addon : std::as_const(installed)) {
            const auto manifest = addons::manifestIn(addon.folder);
            if (!manifest)
                continue;
            try {
                const addons::Newer newer = m_installer.newer(addon.folder, *manifest);
                const bool isDisabled = newer.reason == addons::Newer::Disabled;
                if (newer.version != 0) {
                    updates.append({addon, *manifest, newer.version});
                } else if (!name.isEmpty() || isDisabled) {
                    // Always explain why an addon was disabled
                    print(u"%1: %2"_s.arg(addon.id, newer.why));
                    said = said || isDisabled;
                }
            } catch (const Failure &failure) {
                print(u"%1: could not check for an update: %2"_s.arg(addon.id, failure.text));
                failed = true;
            }
        }
        if (name.isEmpty() && updates.isEmpty()) {
            if (!failed && !said)
                print(u"Everything is up to date."_s);
        } else if (name.isEmpty() && !all) {
            listUpdates(updates);
        } else {
            if (!updates.isEmpty())
                tellOfStatistics();
            for (const Update &found : std::as_const(updates)) {
                if (found.addon.type == addons::Type::Config && !all) {
                    const QString link = found.manifest[u"source"_s].toString();
                    return install(link.isEmpty() ? found.addon.id : link);
                }
                failed = !updateOne(found) || failed;
            }
        }
        return failed ? FAILED : 0;
    }

    int list()
    {
        QList<QStringList> rows;
        bool warns = false;
        for (const addons::Installed &addon : addons::installed()) {
            const auto manifest = addons::manifestIn(addon.folder);
            const QString problem = addon.type == addons::Type::Widget ? widgets::manifestProblem(addon.id) : QString();
            warns = warns || !problem.isEmpty();
            rows.append({addons::titleOf(addon.folder, manifest), addon.id, addons::nameOf(addon.type),
                         versionText(manifest.value_or(QJsonObject())), addons::sourceOf(manifest), problem});
        }
        if (rows.isEmpty()) {
            print(u"No addons or copies of YASB's widgets in "_s + native(paths::configDir()));
            return 0;
        }
        QStringList headers{u"Name"_s, u"Id"_s, u"Type"_s, u"Version"_s, u"Source"_s};
        if (warns)
            headers.append(u"Warning"_s);
        printTable(headers, rows);
        return 0;
    }

private:
    struct Update
    {
        addons::Installed addon;
        QJsonObject manifest;
        int version;
    };

    void print(const QString &text) const { m_terminal.print(text); }

    int fail(const QString &text) const
    {
        print(text);
        return FAILED;
    }

    bool agrees(const QString &question) const
    {
        return m_terminal.ask(question + u" [y/N] "_s).compare(u"y"_s, Qt::CaseInsensitive) == 0;
    }

    QString colored(const QString &text, const QString &color) const
    {
        return m_terminal.colored ? u"\033[%1m%2\033[0m"_s.arg(color, text) : text;
    }

    int noWidget(const QString &name) const
    {
        return fail(u"YASB has no widget '%1'. Run 'yasbc addons search %1' to look for an addon."_s.arg(name));
    }

    static QJsonObject builtin(const QString &name)
    {
        return QJsonObject::fromVariantMap(widgets::builtinManifest(name));
    }

    // Prints rows aligned with the headers and a separator line. A row can have more cells than there are headers.
    void printTable(const QStringList &headers, const QList<QStringList> &rows) const
    {
        const auto line = [&](const QStringList &row) {
            QString text;
            for (qsizetype column = 0; column < headers.size(); ++column) {
                qsizetype width = headers[column].size();
                for (const QStringList &other : rows)
                    width = qMax(width, other[column].size());
                text += (column > 0 ? u"  "_s : QString()) + row[column].leftJustified(width);
            }
            while (text.endsWith(u' '))
                text.chop(1);
            return text;
        };
        const QString header = line(headers);
        print(header);
        print(QString(header.size(), u'-'));
        for (const QStringList &row : rows)
            print(line(row));
    }

    // Shows the notice that installs are counted, but only once
    void tellOfStatistics() const
    {
        addons::Settings settings = addons::Settings::load();
        if (!settings.countInstalls || settings.noticeSeen)
            return;
        print(u"Install statistics: YASB sends anonymous statistics when you install or update an addon, so we can see "
              "which addons people use. You can turn this off at any time in YASB Addons > Settings.\n"_s);
        settings.noticeSeen = true;
        settings.save();
    }

    int installBuiltin(const QString &name, bool full, bool force)
    {
        const QString widget = builtin(name)[u"id"_s].toString();
        if (widget.isEmpty())
            return noWidget(name);
        const QString folder = addons::folderFor(widget, addons::Type::Widget);
        try {
            std::optional<QString> settings;
            if (!full) {
                const QByteArray text = files::read(u"%1/Yasb/Widgets/%2/%2.qml"_s.arg(paths::qmlModulesDir(), widget));
                settings = addons::settingsCopy(widget, QString::fromUtf8(text));
                if (!settings)
                    return fail(u"%1 has no settings. Use --full to install the whole widget."_s.arg(widget));
            }
            if (QFileInfo::exists(folder) && !force)
                return fail(u"%1 already exists. Use --force to replace it."_s.arg(native(folder)));
            m_installer.copyBuiltin(widget, settings);
        } catch (const Failure &failure) {
            return fail(u"Could not install %1: %2"_s.arg(widget, failure.text));
        }
        print(full ? u"Installed %1 to %2"_s.arg(widget, native(folder))
                   : u"Installed %1 settings to %2"_s.arg(widget, native(u"%1/%2.qml"_s.arg(folder, widget))));
        return 0;
    }

    int installAddon(const QString &name, std::optional<int> version, bool force)
    {
        QJsonObject entry, release;
        try {
            entry = m_repository.index().value(name.toLower());
            if (entry.isEmpty())
                throw Failure{u"not in "_s + addons::repositoryName()};
            release = Repository::release(entry, version);
        } catch (const Failure &failure) {
            return fail(u"Could not install %1: %2"_s.arg(name, failure.text));
        }
        const QString title = u"%1 v%2"_s.arg(entry[u"title"_s].toString(), versionText(release));
        tellOfStatistics();
        if (const QString url = issueUrl(release); !url.isEmpty())
            print(u"%1 has known problems. Some parts may not work with the newest YASB: %2"_s.arg(title, url));
        return installFiles(entry, title, force, {}, [&] { return m_installer.installRelease(entry, release); });
    }

    int installLink(const QString &link, bool force)
    {
        QJsonObject manifest;
        try {
            manifest = m_installer.linkManifest(link);
            m_installer.checkNotOfficial(manifest);
        } catch (const Failure &failure) {
            return fail(u"Could not install %1: %2"_s.arg(link, failure.text));
        }
        const QString title = u"%1 v%2"_s.arg(manifest[u"title"_s].toString(), versionText(manifest));
        const QString warning = u"%1\n\n  %2 (%3)\n  %4\n\n%5\n"_s.arg(
            colored(u"WARNING: This addon is not from "_s + addons::repositoryName(), u"93"_s), title,
            manifest[u"type"_s].toString(), link,
            colored(u"YASB's developers have not reviewed it and are not responsible for any damage it causes.\n"
                    "Addons run code with your user rights: they can read, change and delete your files.\n"
                    "Review the code yourself and install it only if you trust the author."_s,
                    u"93"_s));
        return installFiles(manifest, title, force, warning, [&] { return m_installer.installLink(link, manifest); });
    }

    // Installs an addon by calling work, after asking the user if that is necessary
    int installFiles(const QJsonObject &addon, const QString &title, bool force, const QString &warning,
                     const std::function<QString()> &work)
    {
        const QString id = addon[u"id"_s].toString();
        const std::optional<addons::Type> type = addons::typeIn(addon);
        if (!type)
            return fail(u"Could not install %1: this version of YASB doesn't know its type"_s.arg(id));
        const bool isConfig = type == addons::Type::Config;
        const QString folder = addons::folderFor(id, *type);
        if (!isConfig && !force && QFileInfo::exists(folder))
            return fail(u"%1 already exists. Use update, or --force to replace it."_s.arg(native(folder)));
        if (!warning.isEmpty())
            print(warning);
        if (isConfig)
            print(u"%1 replaces your whole config. Yours is saved first."_s.arg(title));
        if ((isConfig || !warning.isEmpty()) && !agrees(u"Do you want to install it?"_s))
            return FAILED;
        QString backup;
        try {
            const Uninterrupted uninterrupted;
            backup = work();
        } catch (const Failure &failure) {
            return fail(u"Could not install %1: %2"_s.arg(id, failure.text));
        }
        if (isConfig) {
            print(u"Saved your config to "_s + native(backup));
            print(u"%1 is your config now."_s.arg(title));
            return 0;
        }
        print(u"Installed %1 to %2"_s.arg(title, native(folder)));
        const QString use = type == addons::Type::Widget ? u"Add %1 to a bar's widgets"_s.arg(id)
                                                         : u"Set a bar's %1 to %2"_s.arg(addons::nameOf(*type), id);
        print(u"%1 in %2 to use it."_s.arg(use, configFile()));
        return 0;
    }

    void listUpdates(const QList<Update> &updates) const
    {
        QList<QStringList> rows;
        for (const Update &update : updates) {
            rows.append({addons::titleOf(update.addon.folder, update.manifest), update.addon.id,
                         addons::nameOf(update.addon.type), versionText(update.manifest),
                         QString::number(update.version), addons::sourceOf(update.manifest)});
        }
        printTable({u"Name"_s, u"Id"_s, u"Type"_s, u"Version"_s, u"Available"_s, u"Source"_s}, rows);
        print(u"\n%1 update%2 available."_s.arg(rows.size()).arg(rows.size() > 1 ? u"s"_s : QString()));
        print(u"Run 'yasbc addons update <id>' for one, or 'yasbc addons update --all' for all."_s);
    }

    // Returns false if the update failed
    bool updateOne(const Update &update)
    {
        const QString &id = update.addon.id;
        if (update.addon.type == addons::Type::Config) {
            print(u"%1: v%2 replaces your whole config. Run 'yasbc addons update %1' for it."_s.arg(id).arg(
                update.version));
            return true;
        }
        if (addons::isChanged(update.addon.folder)) {
            print(u"You changed files in %1. Updating replaces your changes."_s.arg(id));
            if (!agrees(u"Do you want to update it?"_s))
                return true;
        }
        try {
            const Uninterrupted uninterrupted;
            print(u"%1: %2"_s.arg(id, m_installer.update(update.addon.folder, update.manifest).text()));
        } catch (const Failure &failure) {
            print(u"%1: could not update: %2"_s.arg(id, failure.text));
            return false;
        }
        return true;
    }

    addons::Installer &m_installer;
    Repository &m_repository;
    cli::Terminal m_terminal;
};

} // namespace

int cli::runAddons(const Parsed &parsed)
{
    // Errors are printed to the terminal, so turn off log messages of lower levels
    QLoggingCategory::setFilterRules(u"*.info=false\n*.debug=false"_s);
    addons::Installer installer;
    return runAddons(parsed, installer, {console::print, console::ask, console::isColored()});
}

int cli::runAddons(const Parsed &parsed, addons::Installer &installer, const Terminal &terminal)
{
    Commands commands(installer, terminal);
    const QString action = parsed.path.value(1), id = parsed.value(u"id"_s);
    if (action == "search"_L1)
        return commands.search(parsed.value(u"text"_s));
    if (action == "show"_L1)
        return commands.show(id, parsed.has(u"--versions"_s));
    if (action == "update"_L1)
        return commands.update(id, parsed.has(u"--all"_s));
    if (action == "list"_L1)
        return commands.list();
    std::optional<int> version;
    if (parsed.has(u"--version"_s)) {
        bool isNumber = false;
        version = parsed.value(u"--version"_s).toInt(&isNumber);
        if (!isNumber) {
            terminal.print(u"--version needs a whole number, not '%1'."_s.arg(parsed.value(u"--version"_s)));
            return 2;
        }
    }
    return commands.install(id, version, parsed.has(u"--full"_s), parsed.has(u"--force"_s));
}
