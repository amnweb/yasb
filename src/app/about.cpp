#include "app/about.h"

#include "core/background.h"
#include "core/paths.h"
#include "core/settings.h"
#include "updater/update.h"
#include "win/shell/shell.h"

#include <QUrl>

using namespace std::chrono_literals;

namespace {
const QString CHANNEL = QString::fromLatin1(settings::CHANNEL);
bool isPullRequest()
{
    return CHANNEL.startsWith(u"pr-"_s);
}
} // namespace

About::About(updater::Outside outside, QObject *parent)
    : QObject(parent)
    , m_outside(std::move(outside))
    , m_state(updater::canUpdate(m_outside) ? u"idle"_s : u"unsupported"_s)
{
    m_reset.setSingleShot(true);
    connect(&m_reset, &QTimer::timeout, this, [this] { setState(u"idle"_s); });
}

QString About::version() const
{
    return u"Version %1 %2 (%3)"_s.arg(QLatin1StringView(settings::VERSION), QLatin1StringView(settings::ARCHITECTURE),
                                       CHANNEL);
}

QString About::releaseUrl() const
{
    const QString github = githubUrl(), kind = CHANNEL.section(u'-', 0, 0);
    if (isPullRequest()) {
        bool ok = false;
        const int number = CHANNEL.section(u'-', 1, 1).toInt(&ok);
        return ok ? u"%1/pull/%2"_s.arg(github).arg(number) : github;
    }
    if (CHANNEL.startsWith(u"preview-"_s) || CHANNEL.startsWith(u"dev-"_s))
        return u"%1/releases/tag/%2"_s.arg(github, kind);
    return u"%1/releases/tag/v%2"_s.arg(github, QLatin1StringView(settings::VERSION));
}

QString About::releaseLabel() const
{
    return isPullRequest() ? u"PR details"_s : u"Release notes"_s;
}

QString About::githubUrl() const
{
    return QString::fromLatin1(settings::GITHUB_URL);
}

QString About::siteUrl() const
{
    return QString::fromLatin1(settings::WEBSITE_URL);
}

QString About::docSiteUrl() const
{
    return settings::docsUrl();
}

QString About::iconUrl() const
{
    return QUrl::fromLocalFile(paths::appIcon()).toString();
}

QString About::unsupportedReason() const
{
    return updater::whyNot(m_outside);
}

void About::open(const QString &url)
{
    win::shellOpen(url);
}

void About::openConfig()
{
    win::shellOpen(paths::configDir());
}

void About::checkForUpdates()
{
    if (m_state == "available"_L1) {
        emit updateRequested(QVariant::fromValue(*m_release));
        return;
    }
    if (m_state == "checking"_L1 || m_state == "unsupported"_L1)
        return;
    m_reset.stop();
    setState(u"checking"_s);
    background::run(
        this, [outside = m_outside] { return updater::findUpdate(outside); },
        [this](const std::optional<updater::Release> &release, const QString &failure) {
            m_release = release;
            if (!failure.isEmpty()) {
                qInfo().noquote() << "Could not check for a new YASB:" << failure;
                setState(u"failed"_s);
                m_reset.start(3200ms);
            } else if (release) {
                setState(u"available"_s);
            } else {
                setState(u"latest"_s);
                m_reset.start(2400ms);
            }
        },
        u"The check failed"_s);
}

void About::setState(const QString &state)
{
    m_state = state;
    emit stateChanged();
}
