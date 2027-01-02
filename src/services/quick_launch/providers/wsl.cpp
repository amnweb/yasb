#include "services/quick_launch/providers/providers.h"
#include "services/quick_launch/terminal.h"
#include "services/quick_launch/wsl_distributions.h"
#include "win/system/run_program.h"

namespace {

// In milliseconds
constexpr int TIMEOUT = 15'000;
// The exit code of wsl --status if WSL itself isn't installed
constexpr int NOT_INSTALLED = 50;

const QString ICON = u"wsl"_s;

struct Installed
{
    bool hasWsl = false;
    QList<WslDistribution> distributions;
};

SearchResult hint(const QString &title, const QString &description, const QString &icon = ICON)
{
    return {.title = title, .description = description, .icon = quickLaunchIcon(icon)};
}

class Wsl : public Provider
{
public:
    explicit Wsl(const ProviderSettings &settings)
        : Provider(settings)
        , m_program(option(u"program"_s, u"wsl.exe"_s))
    {
    }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        if (!m_installed) {
            load();
            SearchResult loading = hint(u"Loading WSL distributions..."_s, u"Please wait"_s);
            loading.isLoading = true;
            return {loading};
        }
        if (!m_installed->hasWsl) {
            SearchResult install = hint(u"WSL is not installed"_s, u"Press Enter to run: wsl --install"_s,
                                        u"warning"_s);
            install.data[u"install"_s] = QString();
            return {install};
        }
        QList<SearchResult> installed, online;
        QStringList names;
        for (const WslDistribution &distribution : std::as_const(m_installed->distributions)) {
            names.append(distribution.name.toLower());
            if (distribution.name.contains(text, Qt::CaseInsensitive))
                installed.append(row(distribution));
        }
        for (const auto &[name, longName] : std::as_const(m_online)) {
            if (names.contains(name.toLower())
                || !(name.contains(text, Qt::CaseInsensitive) || longName.contains(text, Qt::CaseInsensitive)))
                continue;
            SearchResult result = hint(name, longName, u"wsl-online"_s);
            result.data[u"install"_s] = name;
            online.append(result);
        }
        if (!installed.isEmpty())
            installed.prepend({.title = u"Installed Distributions"_s, .isSeparator = true});
        else if (names.isEmpty() && text.isEmpty())
            installed.append(hint(u"No distributions installed"_s, u"Install one from the list below"_s));
        if (!online.isEmpty())
            online.prepend({.title = u"Available Online"_s, .isSeparator = true});
        const QList<SearchResult> results = installed + online;
        if (results.isEmpty())
            return {hint(u"No WSL distributions found"_s, u"Try a different search term"_s)};
        return results;
    }

    Outcome open(const SearchResult &result) override
    {
        if (result.data.contains(u"install"_s)) {
            const QString name = result.data[u"install"_s].toString();
            QStringList command{u"cmd.exe"_s, u"/k"_s, u"wsl.exe"_s, u"--install"_s};
            if (!name.isEmpty())
                command << u"-d"_s << name;
            runInTerminal(command);
            return Close;
        }
        if (WslDistribution *distribution = find(result))
            setRunning(*distribution, !distribution->isRunning);
        return Stay;
    }

    Outcome runAction(const QString &action, const SearchResult &result) override
    {
        WslDistribution *distribution = find(result);
        if (distribution == nullptr)
            return Stay;
        if (action == u"open_shell") {
            runInTerminal({u"wsl.exe"_s, u"-d"_s, distribution->name});
            return Close;
        }
        if (action == u"start" || action == u"stop") {
            setRunning(*distribution, action == u"start");
            return Stay;
        }
        change({action == u"set_default" ? u"--set-default"_s : u"--unregister"_s, distribution->name});
        return Stay;
    }

    // The state can be different when the popup is opened the next time
    void popupClosed() override
    {
        m_installed.reset();
        m_online.clear();
        m_busy.clear();
        m_loading = false;
        ++m_session;
    }

private:
    WslDistribution *find(const SearchResult &result)
    {
        if (!m_installed)
            return nullptr;
        const auto distribution = std::ranges::find(m_installed->distributions, result.data.value(u"name"_s).toString(),
                                                    &WslDistribution::name);
        return distribution != m_installed->distributions.end() ? &*distribution : nullptr;
    }

    SearchResult row(const WslDistribution &distribution) const
    {
        QStringList parts{distribution.isRunning ? u"Running"_s : u"Stopped"_s};
        if (!distribution.version.isEmpty())
            parts.append(u"WSL"_s + distribution.version);
        if (distribution.isDefault)
            parts.append(u"Default"_s);
        parts.append(distribution.isRunning ? u"Enter to Stop"_s : u"Enter to Start"_s);
        SearchResult result = hint(distribution.name, parts.join(u" · "_s),
                                   distribution.isRunning ? u"wsl-running"_s : u"wsl-stopped"_s);
        result.data[u"name"_s] = distribution.name;
        result.isLoading = m_busy.contains(distribution.name);
        if (distribution.isRunning)
            result.actions = {{u"open_shell"_s, u"Open shell"_s},
                              {.id = u"stop"_s, .label = u"Stop"_s, .separatorBefore = true}};
        else
            result.actions = {{u"start"_s, u"Start"_s}, {u"open_shell"_s, u"Open shell"_s}};
        if (!distribution.isDefault)
            result.actions.append({.id = u"set_default"_s, .label = u"Set as default"_s, .separatorBefore = true});
        result.actions.append(
            {.id = u"unregister"_s, .label = u"Unregister (remove) distribution"_s, .separatorBefore = true});
        return result;
    }

    // Runs wsl.exe on a separate thread, because it can take seconds. The result is ignored if the popup was closed in
    // the meantime.
    template<typename Work, typename Done>
    void run(Work work, Done done)
    {
        inBackground(std::move(work), [this, done = std::move(done), session = m_session](const auto &result) {
            if (session != m_session)
                return;
            done(result);
            emit changed();
        });
    }

    void load()
    {
        if (std::exchange(m_loading, true))
            return;
        run(
            [program = m_program] {
                if (win::runProgram(program, {u"--status"_s}, TIMEOUT).exitCode == NOT_INSTALLED)
                    return Installed{};
                const auto list = win::runProgram(program, {u"--list"_s, u"--verbose"_s}, TIMEOUT);
                // wsl.exe returns an error if there are no distributions
                if (list.exitCode != 0)
                    return Installed{true, {}};
                const auto running = win::runProgram(program, {u"--list"_s, u"--running"_s, u"--quiet"_s}, TIMEOUT);
                return Installed{true, parseInstalledWsl(wslText(list.output),
                                                         running.exitCode == 0 ? wslText(running.output) : QString())};
            },
            [this](const Installed &installed) {
                m_loading = false;
                m_installed = installed;
                if (installed.hasWsl && m_online.isEmpty() && option(u"show_online"_s, true))
                    loadOnline();
            });
    }

    void loadOnline()
    {
        run(
            [program = m_program] {
                const auto list = win::runProgram(program, {u"--list"_s, u"--online"_s}, TIMEOUT);
                return list.exitCode == 0 ? parseOnlineWsl(wslText(list.output)) : QList<std::pair<QString, QString>>();
            },
            [this](const QList<std::pair<QString, QString>> &online) { m_online = online; });
    }

    void setRunning(const WslDistribution &distribution, bool running)
    {
        const QString name = distribution.name;
        if (m_busy.contains(name))
            return;
        m_busy.insert(name);
        emit changed();
        // A distribution stops automatically if no process is running in it
        const QStringList arguments = running
                                          ? QStringList{u"-d"_s, name,    u"-e"_s,
                                                        u"sh"_s, u"-c"_s, u"nohup sleep infinity > /dev/null 2>&1 &"_s}
                                          : QStringList{u"--terminate"_s, name};
        run([program = m_program, arguments] { return win::runProgram(program, arguments, TIMEOUT).exitCode; },
            [this, name, running](int exitCode) {
                m_busy.remove(name);
                if (exitCode != 0)
                    qWarning().noquote() << "Could not start or stop" << name << "- wsl.exe ended with" << exitCode;
                for (WslDistribution &each : m_installed->distributions) {
                    if (each.name == name && exitCode == 0)
                        each.isRunning = running;
                }
            });
    }

    // Runs a command that changes the list
    void change(const QStringList &arguments)
    {
        m_busy.insert(arguments.last());
        emit changed();
        run([program = m_program, arguments] { return win::runProgram(program, arguments, 4 * TIMEOUT).exitCode; },
            [this, arguments](int exitCode) {
                m_busy.remove(arguments.last());
                if (exitCode != 0)
                    qWarning().noquote() << "wsl.exe" << arguments.join(u' ') << "ended with" << exitCode;
                m_installed.reset();
            });
    }

    const QString m_program;
    // Empty until wsl.exe has returned the list
    std::optional<Installed> m_installed;
    QList<std::pair<QString, QString>> m_online;
    // Distributions that are being started, stopped or changed
    QSet<QString> m_busy;
    bool m_loading = false;
    int m_session = 0;
};

} // namespace

Provider *makeWsl(const ProviderSettings &settings)
{
    return new Wsl(settings);
}
