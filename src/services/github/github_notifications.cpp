#include "services/github/github_notifications.h"

#include "services/common/shared.h"
#include "services/github/github_account.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>

namespace {
constexpr int SHORTEST_INTERVAL = 60'000;
constexpr int LONGEST_INTERVAL = 3'600'000;
constexpr int MOST_NOTIFICATIONS = 100;
} // namespace

GitHubNotifications::GitHubNotifications(QObject *parent)
    : QObject(parent)
{
    // Wait until QML has set all properties
    m_join.setSingleShot(true);
    m_join.setInterval(0);
    connect(&m_join, &QTimer::timeout, this, &GitHubNotifications::join);
    m_join.start();
    // This can also happen in the popup of another widget
    connect(&GitHubAccount::instance(), &GitHubAccount::changed, this, &GitHubNotifications::join);
    connect(&m_signIn, &GitHubSignIn::changed, this, &GitHubNotifications::authChanged);
    connect(&m_signIn, &GitHubSignIn::succeeded, this,
            [](const QString &token) { GitHubAccount::instance().setToken(token); });
    connect(&m_signIn, &GitHubSignIn::failed, this, [this](const QString &error) {
        m_state.error = error;
        emit stateChanged();
    });
}

GitHubNotifications::~GitHubNotifications() = default;

template<typename T>
bool GitHubNotifications::change(T &setting, const T &value)
{
    if (setting == value)
        return false;
    setting = value;
    emit settingsChanged();
    return true;
}

void GitHubNotifications::setToken(const QString &token)
{
    if (change(m_token, token))
        m_join.start();
}

void GitHubNotifications::setUpdateInterval(int interval)
{
    if (change(m_updateInterval, std::clamp(interval, SHORTEST_INTERVAL, LONGEST_INTERVAL)))
        m_join.start();
}

void GitHubNotifications::setMaxNotifications(int count)
{
    if (change(m_maxNotifications, std::clamp(count, 1, MOST_NOTIFICATIONS)))
        m_join.start();
}

void GitHubNotifications::setShowCommentCount(bool show)
{
    if (change(m_showCommentCount, show))
        m_join.start();
}

void GitHubNotifications::setOnlyUnread(bool only)
{
    if (change(m_onlyUnread, only))
        publish();
}

void GitHubNotifications::setReasonFilters(const QStringList &reasons)
{
    if (change(m_reasonFilters, reasons))
        publish();
}

void GitHubNotifications::setShowProfile(bool show)
{
    if (change(m_showProfile, show))
        publish();
}

bool GitHubNotifications::join()
{
    m_join.stop();
    GitHubFeed::Key key{m_token.trimmed(), m_maxNotifications, m_showCommentCount, m_updateInterval};
    m_usesSignIn = key.token.isEmpty();
    if (m_usesSignIn)
        key.token = GitHubAccount::instance().token();
    const bool joins = key != m_joined;
    if (joins) {
        if (m_feed != nullptr)
            m_feed->disconnect(this);
        m_joined = key;
        m_feed = key.token.isEmpty() ? nullptr : sharedFor<GitHubFeed>(key);
        if (m_feed != nullptr)
            connect(m_feed.get(), &GitHubFeed::changed, this, &GitHubNotifications::publish);
    }
    publish();
    return joins;
}

void GitHubNotifications::publish()
{
    QVariantList notifications;
    int unread = 0;
    QVariantMap profile;
    State state;
    if (m_feed != nullptr) {
        QStringList reasons = m_reasonFilters;
        reasons.removeAll(QString());
        for (const GitHubNotification &notification : m_feed->notifications()) {
            if (!reasons.isEmpty() && !reasons.contains(notification.reason, Qt::CaseInsensitive))
                continue;
            unread += notification.unread;
            if (notification.unread || !m_onlyUnread)
                notifications.append(notification.toVariant());
        }
        profile = m_feed->profile();
        state = {m_feed->isLoading(), m_feed->error(), m_feed->isRejected() && m_usesSignIn};
        if (m_feed->isRejected())
            state.error = m_usesSignIn ? u"GitHub signed YASB out. Sign in again."_s
                                       : u"GitHub rejected the token. Update or remove it."_s;
    }
    if (notifications != m_notifications || unread != m_unreadCount) {
        m_notifications = notifications;
        m_unreadCount = unread;
        emit dataChanged();
    }
    if (profile != m_profile) {
        m_profile = profile;
        emit profileChanged();
    }
    if (state != m_state) {
        m_state = state;
        emit stateChanged();
    }
    if (m_showProfile && m_feed != nullptr && !m_feed->isLoading() && m_feed->error().isEmpty())
        m_feed->fetchProfile();
}

void GitHubNotifications::refresh()
{
    // If this joined another feed, it is already up to date
    if (!join() && m_feed != nullptr)
        m_feed->fetch();
}

void GitHubNotifications::markRead(const QString &id)
{
    if (m_feed != nullptr)
        m_feed->markRead(id);
}

void GitHubNotifications::markAllRead()
{
    if (m_feed == nullptr)
        return;
    if (m_reasonFilters.isEmpty())
        return m_feed->markAllRead();
    // GitHub can only mark all notifications, including the ones hidden by this widget
    const QVariantList shown = m_notifications;
    for (const QVariant &notification : shown) {
        if (notification.toMap()[u"unread"_s].toBool())
            markRead(notification.toMap()[u"id"_s].toString());
    }
}

void GitHubNotifications::openNotification(const QString &id)
{
    if (m_feed == nullptr)
        return;
    const QList<GitHubNotification> notifications = m_feed->notifications();
    const auto found = std::ranges::find(notifications, id, &GitHubNotification::id);
    if (found != notifications.end() && github::isPage(found->url) && QDesktopServices::openUrl(found->url)
        && found->unread)
        markRead(id);
}

void GitHubNotifications::openSignInPage()
{
    if (github::isPage(m_signIn.page()))
        QDesktopServices::openUrl(m_signIn.page());
}

void GitHubNotifications::copyCode()
{
    if (!m_signIn.code().isEmpty())
        QGuiApplication::clipboard()->setText(m_signIn.code());
}
