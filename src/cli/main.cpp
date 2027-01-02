#include "app/command_client.h"
#include "app/command_server.h"
#include "cli/addons.h"
#include "cli/cloud.h"
#include "cli/console.h"
#include "cli/crash_dumps.h"
#include "cli/desktops_check.h"
#include "cli/logon_task.h"
#include "cli/table.h"
#include "cli/update.h"
#include "config/qml_ini.h"
#include "core/links.h"
#include "core/paths.h"
#include "core/version.h"
#include "win/shell/shell.h"
#include "win/system/process.h"

#include <QGuiApplication>
#include <QProcess>
#include <QScreen>

#include <filesystem>

#include <shellapi.h>
#include <shlobj.h>

namespace {

using console::print;

const QString YASB = u"yasb.exe"_s;

int send(const QString &command)
{
    const QString problem = commands::send(command);
    if (!problem.isEmpty())
        print(problem);
    return problem.isEmpty() ? 0 : 1;
}

QDateTime buildTime()
{
    const auto *program = reinterpret_cast<const char *>(GetModuleHandleW(nullptr));
    const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(program);
    const auto *header = reinterpret_cast<const IMAGE_NT_HEADERS *>(program + dos->e_lfanew);
    return QDateTime::fromSecsSinceEpoch(header->FileHeader.TimeDateStamp, QTimeZone::UTC);
}

void killYasb()
{
    if (win::isProcessRunning(YASB))
        QProcess::execute(u"taskkill"_s, {u"/f"_s, u"/im"_s, YASB});
}

int asAdmin(bool (*action)())
{
    if (IsUserAnAdmin())
        return action() ? 0 : 1;
    print(u"Please run this command as an administrator."_s);
    return 1;
}

int start(bool silent)
{
    if (!silent) {
        print(uR"(Start YASB Reborn v%1 in background.

# Community
* Join the Discord https://discord.gg/qkeunvBFgX - Chat, ask questions, share your desktops and more...
* GitHub discussions %2/discussions - Ask questions, share your ideas and more...
* Official Website %3

# Documentation
* Read the docs %4 - how to configure and use YASB

# Support the project
* Consider sponsoring the project on GitHub Sponsors or Buy Me a Coffee
* Thank you for using YASB!
)"_s.arg(QLatin1StringView(yasb::VERSION), QLatin1StringView(links::GITHUB), QLatin1StringView(links::WEBSITE),
         links::docs()));
    }
    if (commands::startYasb())
        return 0;
    print(u"Could not start "_s + QDir::toNativeSeparators(commands::yasbProgram()));
    return 1;
}

int enableAutostart()
{
    if (win::autostart::isEnabled()) {
        print(u"YASB is already set to start on boot."_s);
        return 0;
    }
    const bool enabled = win::autostart::enable(commands::yasbProgram());
    print(enabled ? u"YASB added to startup."_s : u"YASB could not be added to startup."_s);
    return enabled ? 0 : 1;
}

int disableAutostart()
{
    if (!win::autostart::isEnabled()) {
        print(u"Startup entry for YASB not found."_s);
        return 0;
    }
    const bool disabled = win::autostart::disable();
    print(disabled ? u"YASB removed from startup."_s : u"YASB could not be removed from startup."_s);
    return disabled ? 0 : 1;
}

int followLog()
{
    print(u"Starting YASB log client. Press Ctrl+C to exit."_s);
    for (;;) {
        const HANDLE pipe = commands::openPipe(pipes::LOG, GENERIC_READ);
        if (pipe == INVALID_HANDLE_VALUE) {
            // YASB isn't running or is restarting, so try again
            Sleep(100);
            continue;
        }
        QByteArray text;
        char buffer[4096];
        DWORD size = 0;
        while (ReadFile(pipe, buffer, sizeof buffer, &size, nullptr)) {
            text.append(buffer, size);
            // Only print complete lines, because a character can be split between two reads
            if (const qsizetype end = text.lastIndexOf('\n'); end >= 0) {
                print(QString::fromUtf8(text.first(end)));
                text.remove(0, end + 1);
            }
        }
        CloseHandle(pipe);
    }
}

int printMonitors(int argc, char *argv[])
{
    const QGuiApplication app(argc, argv);
    const bool colored = console::isColored();
    const auto known = [](const QString &text) { return text.isEmpty() ? u"Unknown"_s : text; };
    int number = 0;
    for (const QScreen *screen : QGuiApplication::screens()) {
        const QRect area = screen->geometry();
        const QString title = u"Monitor %1:"_s.arg(++number);
        print(colored ? u"\033[4m%1\033[0m"_s.arg(title) : title);
        print(u"  Name: "_s + screen->name());
        print(u"  Resolution: %1x%2"_s.arg(area.width()).arg(area.height()));
        print(u"  Position: (%1,%2) to (%3,%4)"_s.arg(area.x())
                  .arg(area.y())
                  .arg(area.x() + area.width())
                  .arg(area.y() + area.height()));
        print(u"  Primary: "_s + (screen == QGuiApplication::primaryScreen() ? u"Yes"_s : u"No"_s));
        print(u"  Scale Factor: %1"_s.arg(screen->devicePixelRatio(), 0, 'f', 2));
        print(u"  Manufacturer: "_s + known(screen->manufacturer()));
        print(u"  Model: %1\n"_s.arg(known(screen->model())));
    }
    return 0;
}

int reset()
{
    const QString answer = console::ask(
        u"YASB will be stopped if it is running.\nDo you want to continue and restore default config files and clear "
        u"the cache? (Y/n): "_s);
    // Pressing Enter means yes, but Ctrl+C or the end of the input doesn't
    if (answer.isNull() || !QStringList{u""_s, u"y"_s, u"yes"_s}.contains(answer.toLower())) {
        print(u"Reset cancelled."_s);
        return 0;
    }
    killYasb();
    bool failed = false;
    const auto remove = [&](const std::filesystem::path &path) {
        std::error_code error;
        // If the path is a link or junction, this only deletes the link and not its target
        std::filesystem::remove_all(path, error);
        const QString name = QString::fromStdWString(path.wstring());
        failed = failed || error;
        print(error ? u"Failed to delete %1: %2"_s.arg(name, win::errorText(DWORD(error.value())))
                    : u"Deleted "_s + name);
    };
    // Without config.yaml, YASB opens the setup on the next start
    const std::filesystem::path config(QDir::toNativeSeparators(paths::configFile()).toStdWString());
    if (std::filesystem::exists(config))
        remove(config);
    std::error_code error;
    std::vector<std::filesystem::path> files;
    for (const auto &entry :
         std::filesystem::directory_iterator(QDir::toNativeSeparators(paths::appData()).toStdWString(), error))
        files.push_back(entry.path());
    for (const auto &path : files)
        remove(path);
    print(failed ? u"Reset finished, but some files are still there."_s : u"Reset complete."_s);
    return failed ? 1 : 0;
}

int writeIni()
{
    const QString folder = QDir::toNativeSeparators(paths::configDir());
    if (const QString error = writeQmlIni(paths::configDir()); !error.isEmpty()) {
        print(u"Failed to write .qmlls.ini and .qmllint.ini: "_s + error);
        return 1;
    }
    print(u"Wrote .qmlls.ini and .qmllint.ini to "_s + folder);
    return 0;
}

int printHelp(const QStringList &path)
{
    const cli::Command &root = cli::root();
    const cli::Command *command = cli::find(root, path);
    if (command == nullptr) {
        const auto styles = console::isColored(true) ? cli::Styles::colored() : cli::Styles();
        console::printError(
            cli::errorText(root, root.name, u"no command '%1'"_s.arg(path.join(u' ')), styles).trimmed());
        return 2;
    }
    const auto styles = console::isColored() ? cli::Styles::colored() : cli::Styles();
    print(cli::helpText(*command, (QStringList{root.name} + path).join(u' '), styles).trimmed());
    return 0;
}

} // namespace

int main(int argc, char *argv[])
{
    const cli::Command &root = cli::root();
    const cli::Parsed parsed = cli::parse(root, win::programArguments());
    if (!parsed.error.isEmpty()) {
        const cli::Command *command = cli::find(root, parsed.path);
        const auto styles = console::isColored(true) ? cli::Styles::colored() : cli::Styles();
        console::printError(
            cli::errorText(*command, (QStringList{root.name} + parsed.path).join(u' '), parsed.error, styles)
                .trimmed());
        return 2;
    }
    if (parsed.help)
        return printHelp(parsed.path);

    const QString command = parsed.path.value(0);
    const bool silent = parsed.has(u"--silent"_s), task = parsed.has(u"--task"_s);
    if (command == u"help"_s)
        return printHelp(parsed.values.value(u"command"_s));
    if (command == u"start"_s)
        return start(silent);
    if (command == u"stop"_s) {
        if (!parsed.has(u"--force"_s))
            return send(command);
        killYasb();
        return 0;
    }
    if (command == u"reload"_s) {
        if (!win::isProcessRunning(YASB)) {
            print(u"YASB is not running. Reload aborted."_s);
            return 1;
        }
        if (!silent)
            print(u"Reload YASB..."_s);
        return send(command);
    }
    if (command.endsWith(u"-bar"_s)) {
        const QString screen = parsed.value(u"--screen"_s);
        return send(screen.isEmpty() ? command : u"%1 --screen %2"_s.arg(command, screen));
    }
    if (command == u"enable-autostart"_s)
        return task ? asAdmin(logontask::create) : enableAutostart();
    if (command == u"disable-autostart"_s)
        return task ? asAdmin(logontask::remove) : disableAutostart();
    if (command == u"enable-crash-dumps"_s)
        return asAdmin(crashdumps::enable);
    if (command == u"disable-crash-dumps"_s)
        return asAdmin(crashdumps::disable);
    if (command == u"monitor-information"_s)
        return printMonitors(argc, argv);
    if (command == u"check-desktops"_s)
        return desktopscheck::run(parsed.has(u"--full"_s));
    if (command == u"log"_s)
        return followLog();
    if (command == u"reset"_s)
        return reset();
    if (command == u"addons"_s || command == u"cloud"_s) {
        const QString action = parsed.path.value(1);
        if (action.isEmpty() || action == u"help"_s)
            return printHelp(QStringList{command} + parsed.values.value(u"command"_s));
        const QCoreApplication app(argc, argv);
        return command == u"cloud"_s ? cli::runCloud(parsed) : cli::runAddons(parsed);
    }
    if (command == u"update"_s || command == u"set-channel"_s) {
        const QCoreApplication app(argc, argv);
        return cli::runUpdate(parsed);
    }
    if (command == u"config-dir"_s) {
        win::shellOpenAndWait(QDir::toNativeSeparators(paths::configDir()));
        return 0;
    }
    if (command == u"write-qml-ini"_s) {
        // Qt needs an application object to find its own folders
        const QCoreApplication app(argc, argv);
        return writeIni();
    }
    if (parsed.has(u"--config"_s)) {
        print(QDir::toNativeSeparators(paths::configDir()));
        return 0;
    }
    if (parsed.has(u"--version"_s)) {
        print(uR"(YASB Reborn v%1 %2 (%3)
Commit: %4
Built: %5
Qt: %6
Compiler: %7)"_s.arg(QLatin1StringView(yasb::VERSION), QLatin1StringView(yasb::ARCHITECTURE),
                     QLatin1StringView(yasb::CHANNEL), QLatin1StringView(yasb::COMMIT),
                     buildTime().toString(u"yyyy-MM-dd HH:mm 'UTC'"_s), QLatin1StringView(qVersion()),
                     QLatin1StringView(yasb::COMPILER)));
        return 0;
    }
    return printHelp({});
}
