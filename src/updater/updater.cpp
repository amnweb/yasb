#include "updater/updater.h"

#include "core/background.h"
#include "core/markdown_text.h"
#include "core/settings.h"
#include "updater/update.h"

Updater::Updater(updater::Release release, updater::Outside outside, std::function<void()> exit, QObject *parent)
    : QObject(parent)
    , m_release(std::move(release))
    , m_outside(std::move(outside))
    , m_exit(std::move(exit))
{
}

Updater::~Updater()
{
    m_stop.request_stop();
}

QString Updater::heading() const
{
    return u"%1 - %2"_s.arg(m_release.title(), QLatin1StringView(settings::ARCHITECTURE));
}

void Updater::loadChangelog()
{
    background::run(
        this,
        [text = m_release.changelog.trimmed()] {
            if (text.isEmpty())
                return u"_No changelog provided._"_s;
            return markdown::withShortLinks(markdown::withMarkdownImages(text),
                                            QString::fromLatin1(settings::GITHUB_URL));
        },
        [this](const QString &text, const QString &) {
            m_changelog = text;
            emit changelogChanged();
        },
        u"The changelog could not be prepared"_s);
}

void Updater::download()
{
    if (m_state != "ready"_L1)
        return;
    m_stop = {};
    set(u"downloading"_s, u"Downloading update..."_s);
    // Ignore messages of a download that was cancelled
    const auto tell = [this, window = QPointer(this), stop = m_stop.get_token()](std::function<void()> change) {
        background::post([window, stop, change = std::move(change)] {
            if (window && !stop.stop_requested())
                change();
        });
    };
    background::start([this, tell, release = m_release, outside = m_outside, stop = m_stop.get_token(),
                       window = QPointer(this), exit = m_exit] {
        QString error;
        try {
            const QString installer = updater::download(
                release, [&](int percent) { tell([this, percent] { set(m_state, m_status, percent); }); }, stop);
            tell([this] { set(u"installing"_s, u"Download complete. Launching installer..."_s, 100); });
            outside.closePrograms();
            if (stop.stop_requested())
                throw background::Cancelled{};
            outside.install(installer);
            // Exit even if the window was closed in the meantime
            background::post(exit);
            return;
        } catch (const background::Cancelled &) {
        } catch (...) {
            error = background::caught(u"Something went wrong, and the log has more."_s);
        }
        background::post([this, window, error] {
            if (window)
                set(u"ready"_s, error.isEmpty() ? u"Download cancelled."_s : u"Update failed: "_s + error);
        });
    });
}

void Updater::cancel()
{
    if (m_state != "downloading"_L1 || m_stop.stop_requested())
        return;
    m_stop.request_stop();
    set(m_state, u"Cancelling download..."_s, m_progress);
}

void Updater::set(const QString &state, const QString &status, int progress)
{
    m_state = state;
    m_status = status;
    m_progress = progress;
    emit stateChanged();
}
