#include "services/taskbar/taskbar_pins.h"

#include "core/background.h"
#include "core/json_file.h"
#include "services/recycle_bin/recycle_bin_monitor.h"
#include "services/windows/app_id.h"
#include "services/windows/start_menu.h"
#include "win/system/process.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

#include <shellapi.h>

namespace {

TaskbarPins *shared = nullptr;

const QString FILE_NAME = u"services/taskbar/pins.json"_s;

// Returns the value of a command line option
QString hint(const QString &commandLine, const QString &key)
{
    const QRegularExpression pattern(key + uR"re((?:"([^"]+)"|(\S.*?))(?=\s[-/]|$))re"_s,
                                     QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = pattern.match(commandLine);
    return (match.captured(1) + match.captured(2)).trimmed();
}

// Possible names for the shortcut of the app, starting with the most likely one
QStringList likelyNames(const OpenWindow &window)
{
    const QString line = win::processCommandLine(window.processId);
    QStringList names{hint(line, uR"((?:--?title\s+|--title=|Title=))"_s), hint(line, u"AppName="_s), window.title,
                      window.process(), QFileInfo(window.program).completeBaseName()};
    names.removeAll(QString());
    return names;
}

TaskbarPins::Pin pinOf(const OpenWindow &window)
{
    const AppId id = AppId::parse(window.appId);
    const StartMenu menu;
    const StartMenu::Entry *entry = nullptr;
    if (id.kind == AppId::App)
        entry = menu.withAppId(id.value);
    // Packaged apps don't need a shortcut, but desktop apps with an ID, such as Steam, do
    if (entry == nullptr && !window.program.isEmpty()
        && (id.kind == AppId::Program || (id.kind == AppId::App && !id.value.endsWith(u"!App"_s)))) {
        const QStringList names = likelyNames(window);
        entry = menu.ofProgram(window.program, names);
        if (entry == nullptr)
            entry = menu.named(names);
    }
    if (entry != nullptr)
        return {entry->name, entry->path};
    // Don't use the title of the window, because it can be the name of a document or tab
    return {id.kind == AppId::App ? appName(window) : window.title, {}};
}

// The .msc or .cpl file opened by mmc.exe or rundll32.exe. It contains the icon of the tool.
QString toolFile(const QString &arguments)
{
    for (const QString &argument : QProcess::splitCommand(arguments)) {
        for (const QString &part : argument.split(u',')) {
            if (!part.endsWith(u".msc"_s, Qt::CaseInsensitive) && !part.endsWith(u".cpl"_s, Qt::CaseInsensitive))
                continue;
            const QFileInfo file(QDir(qEnvironmentVariable("SystemRoot", u"C:\\Windows"_s) + u"\\System32"_s), part);
            if (file.isFile())
                return QDir::toNativeSeparators(file.absoluteFilePath());
        }
    }
    return {};
}

// Checks which icon file exists. This reads the disk, so it runs in the background.
IconSource iconOf(const AppId &app, const QString &shortcut)
{
    if (!shortcut.isEmpty() && QFileInfo(shortcut).isFile())
        return IconSource::file(shortcut);
    const QString tool = toolFile(app.arguments);
    return IconSource::file(tool.isEmpty() ? app.value : tool);
}

} // namespace

TaskbarPins *TaskbarPins::instance()
{
    if (shared == nullptr)
        new TaskbarPins(QCoreApplication::instance());
    return shared;
}

TaskbarPins::TaskbarPins(QObject *parent)
    : QObject(parent)
{
    if (shared == nullptr)
        shared = this;
    const QJsonObject saved = readJson(paths::appData(FILE_NAME));
    const QJsonObject apps = saved[u"pinned_apps"_s].toObject();
    for (const QJsonValue &value : saved[u"pinned_order"_s].toArray()) {
        const QString id = value.toString();
        if (!apps.contains(id) || m_pins.contains(id))
            continue;
        const QJsonObject app = apps[id].toObject();
        m_pins.insert(id, {app[u"title"_s].toString(), app[u"shortcut_path"_s].toString()});
        m_ids.append(id);
    }
    findIcons(m_ids);
    watchRecycleBin();
}

TaskbarPins::~TaskbarPins()
{
    if (shared == this)
        shared = nullptr;
}

IconSource TaskbarPins::icon(const QString &id) const
{
    const AppId app = AppId::parse(id);
    if (app.isRecycleBin()) {
        const bool full = RecycleBinMonitor::instance().contents().items > 0;
        return {IconSource::Stock, quint64(full ? SIID_RECYCLERFULL : SIID_RECYCLER), {}};
    }
    if (app.kind == AppId::App)
        return IconSource::app(app.value);
    if (const auto found = m_icons.constFind(id); found != m_icons.constEnd())
        return *found;
    // Not checked yet, so return the most likely file for now
    const QString shortcut = m_pins.value(id).shortcut;
    return IconSource::file(shortcut.isEmpty() ? app.value : shortcut);
}

void TaskbarPins::findIcons(const QStringList &ids)
{
    using Icons = QHash<QString, IconSource>;
    background::run(
        this,
        [ids, pins = m_pins] {
            Icons icons;
            for (const QString &id : ids) {
                if (const AppId app = AppId::parse(id); app.kind != AppId::App && !app.isRecycleBin())
                    icons.insert(id, iconOf(app, pins.value(id).shortcut));
            }
            return icons;
        },
        [this](const Icons &icons, const QString &) {
            bool any = false;
            for (const auto &[id, found] : icons.asKeyValueRange()) {
                if (!m_pins.contains(id))
                    continue;
                any |= found != icon(id);
                m_icons.insert(id, found);
            }
            if (any)
                emit changed();
        },
        // Qt resolves shortcuts with COM and needs a single-threaded apartment for it
        u"Could not look for the icons of the pinned apps"_s, COINIT_APARTMENTTHREADED);
}

void TaskbarPins::add(const OpenWindow &window, int index)
{
    const QString &id = window.appId;
    if (AppId::parse(id).kind == AppId::Unknown)
        return;
    if (!m_pins.contains(id))
        m_pins.insert(id, {window.title, {}});
    if (index >= 0)
        m_ids.removeAll(id);
    if (!m_ids.contains(id))
        m_ids.insert(index < 0 ? m_ids.size() : std::min<qsizetype>(index, m_ids.size()), id);
    save();
    // Reading the Start menu can take almost a second
    background::run(
        this, [window] { return pinOf(window); },
        [this, id = id](const Pin &pin, const QString &error) {
            // The app may have been unpinned in the meantime
            if (!error.isEmpty() || !m_pins.contains(id))
                return;
            m_pins.insert(id, pin);
            m_icons.remove(id);
            findIcons({id});
            save();
        },
        u"Could not look for the app's shortcut."_s, COINIT_APARTMENTTHREADED);
}

void TaskbarPins::remove(const QString &id)
{
    if (m_pins.remove(id)) {
        m_icons.remove(id);
        m_ids.removeAll(id);
        save();
    }
}

void TaskbarPins::move(const QString &id, int index)
{
    const qsizetype from = m_ids.indexOf(id), to = std::clamp<qsizetype>(index, 0, m_ids.size() - 1);
    if (from < 0 || from == to)
        return;
    m_ids.move(from, to);
    save();
}

TaskbarPins::Command TaskbarPins::Command::of(const QString &id, const Pin &pin, const QString &arguments)
{
    const AppId app = AppId::parse(id);
    const QString path = pin.shortcut;
    const bool hasShortcut = !path.isEmpty() && QFileInfo::exists(path);
    if (app.kind == AppId::Unknown)
        return {};
    if (app.kind == AppId::Folder)
        return {app.value, {}, {}};
    if (app.kind == AppId::App && !hasShortcut)
        return {u"shell:AppsFolder\\"_s + app.value, arguments, {}};
    if (app.kind == AppId::App && arguments.isEmpty())
        return {path, {}, {}};

    // Start the program directly, because additional arguments can't be passed to a shortcut
    Command command;
    if (const auto shortcut = hasShortcut ? win::readShortcut(path) : std::nullopt)
        command = {shortcut->target, shortcut->arguments, shortcut->directory};
    const bool programExists = app.kind == AppId::Program && QFileInfo::exists(app.value);
    if (programExists && (command.target.isEmpty() || !app.arguments.isEmpty()))
        command.target = app.value;
    if (command.target.isEmpty())
        return {};
    if (!app.arguments.isEmpty()) {
        const QString more = app.arguments.contains(command.arguments) ? QString() : command.arguments;
        command.arguments = (app.arguments + u' ' + more).trimmed();
    }
    command.arguments = (command.arguments + u' ' + arguments).trimmed();
    if (command.directory.isEmpty() || !QFileInfo(command.directory).isDir())
        command.directory = QDir::toNativeSeparators(QFileInfo(command.target).path());
    return command;
}

void TaskbarPins::save()
{
    QJsonObject apps;
    for (const auto &[id, pin] : m_pins.asKeyValueRange()) {
        QJsonObject app{{u"title"_s, pin.title}};
        if (!pin.shortcut.isEmpty())
            app.insert(u"shortcut_path"_s, pin.shortcut);
        apps.insert(id, app);
    }
    writeJson(paths::appData(FILE_NAME),
              {{u"pinned_apps"_s, apps}, {u"pinned_order"_s, QJsonArray::fromStringList(m_ids)}});
    watchRecycleBin();
    emit changed();
}

void TaskbarPins::watchRecycleBin()
{
    const bool pinned = std::ranges::any_of(m_ids, [](const QString &id) { return AppId::parse(id).isRecycleBin(); });
    if (pinned == (m_binUser != nullptr))
        return;
    m_binUser = pinned ? std::make_unique<QObject>() : nullptr;
    if (pinned) {
        RecycleBinMonitor &monitor = RecycleBinMonitor::instance();
        connect(&monitor, &RecycleBinMonitor::changed, m_binUser.get(), [this] { emit changed(); });
        monitor.join(m_binUser.get());
    }
}
