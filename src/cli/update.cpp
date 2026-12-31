#include "cli/update.h"

#include "cli/console.h"
#include "core/background.h"
#include "core/settings.h"
#include "services/common/http.h"
#include "updater/update.h"

using updater::Release;

namespace {

class Commands
{
public:
    Commands(const updater::Outside &outside, const BarProcess &bar, const cli::Terminal &terminal,
             const std::stop_token &stop)
        : m_outside(outside)
        , m_bar(bar)
        , m_terminal(terminal)
        , m_stop(stop)
    {
    }

    int update()
    {
        if (!updater::canUpdate(m_outside)) {
            m_terminal.print(updater::whyNot(m_outside));
            return 1;
        }
        m_terminal.print(u"Checking for updates..."_s);
        const auto release = updater::findUpdate(m_outside, m_stop);
        if (!release) {
            m_terminal.print(u"YASB Reborn is already up to date (v%1)."_s.arg(m_outside.build.version));
            return 0;
        }
        m_terminal.print(u"Found YASB Reborn: "_s + colored(release->title(), CYAN));
        m_terminal.print(u"Changelog: "_s + changelogOf(release->channel));
        const QString answer = m_terminal.ask(u"\nDo you want to continue with the update? (Y/n): "_s);
        // Pressing Enter means yes, but Ctrl+C or the end of the input doesn't
        if (answer.isNull() || !QStringList{u""_s, u"y"_s, u"yes"_s}.contains(answer.toLower())) {
            m_terminal.print(u"Update canceled."_s);
            return 0;
        }
        return install(*release);
    }

    int setChannel(const QString &channel)
    {
        const QString current = m_outside.build.channel;
        if (current == channel) {
            m_terminal.print(u"You are already on the %1 channel."_s.arg(channel));
            return 0;
        }
        // Also allowed for builds of a pull request, so that users can go back to a normal version
        if (!m_outside.isInstalled()) {
            m_terminal.print(u"This YASB wasn't installed by its installer, so it can't switch channels."_s);
            return 1;
        }
        m_terminal.print(colored(u"WARNING: Switching release channels"_s, YELLOW));
        m_terminal.print(u"\nYou are about to switch from %1 to the %2 channel.\n"_s.arg(colored(current, YELLOW),
                                                                                         colored(channel, YELLOW)));
        m_terminal.print(u"Things to consider:\n"
                         "  * Configuration files may be incompatible between versions\n"
                         "  * You may need to reconfigure some settings after switching\n"
                         "  * Switching channels will download and install a new version of YASB"_s);
        if (updater::isRolling(channel))
            m_terminal.print(u"  * Bugs and instability may be present in the %1 channel"_s.arg(channel));
        m_terminal.print(u"  * Read the changelog: "_s + changelogOf(channel));
        const QString answer = m_terminal.ask(u"\nDo you want to continue? [y/N]: "_s);
        if (!QStringList{u"y"_s, u"yes"_s}.contains(answer.toLower())) {
            m_terminal.print(u"Channel switch canceled."_s);
            return 0;
        }
        m_terminal.print(u"Fetching the %1 release..."_s.arg(channel));
        const Release release = updater::newestRelease(m_outside, channel, m_stop);
        m_terminal.print(u"Found "_s + colored(release.title(), CYAN));
        return install(release);
    }

private:
    static constexpr int YELLOW = 93, CYAN = 96;

    QString colored(const QString &text, int color) const
    {
        return m_terminal.colored ? u"\033[%1m%2\033[0m"_s.arg(color).arg(text) : text;
    }

    static QString changelogOf(const QString &channel)
    {
        return QLatin1StringView(settings::GITHUB_URL) + u"/releases/"_s
               + (updater::isRolling(channel) ? u"tag/"_s + channel : u"latest"_s);
    }

    int install(const Release &release)
    {
        const auto show = [this](const QString &text, bool isLast) {
            if (m_terminal.showProgress)
                m_terminal.showProgress(text, isLast);
        };
        const QString installer = updater::download(
            release,
            [&](int percent) { show(percent < 0 ? u"Downloading..."_s : u"Downloading %1%"_s.arg(percent), false); },
            m_stop);
        show(u"Download completed."_s, true);
        m_outside.closePrograms();
        {
            // The installer starts YASB. If the installation fails before that, this starts YASB again.
            StoppedBar stopped(m_bar);
            m_outside.install(installer);
            stopped.leaveStopped();
        }
        m_terminal.print(u"The installer is running, and starts YASB when it is done."_s);
        return 0;
    }

    const updater::Outside &m_outside;
    const BarProcess &m_bar;
    const cli::Terminal &m_terminal;
    const std::stop_token m_stop;
};

} // namespace

int cli::runUpdate(const Parsed &parsed)
{
    // Errors are printed to the terminal, so turn off log messages of lower levels
    QLoggingCategory::setFilterRules(u"*.info=false\n*.debug=false"_s);
    http::useWindowsTls();
    return runUpdate(parsed, {}, BarProcess::yasb(),
                     {console::print, console::ask, console::isColored(), console::showProgress},
                     console::stopOnInterrupt());
}

int cli::runUpdate(const Parsed &parsed, const updater::Outside &outside, const BarProcess &bar,
                   const Terminal &terminal, const std::stop_token &stop)
{
    try {
        Commands commands(outside, bar, terminal, stop);
        return parsed.path.value(0) == "update"_L1 ? commands.update()
                                                   : commands.setChannel(parsed.value(u"target_channel"_s));
    } catch (const background::Cancelled &) {
        terminal.print(u"\nCanceled."_s);
    } catch (const background::Failure &failure) {
        terminal.print(failure.text);
    }
    return 1;
}
