#include "services/github/github_feed.h"

GitHubFeed::GitHubFeed(const Key &key)
    : m_key(key)
{
    m_next.setInterval(key.interval);
    connect(&m_next, &QTimer::timeout, this, &GitHubFeed::fetch);
    m_next.start();
    connect(&github::Reads::instance(), &github::Reads::marked, this, &GitHubFeed::setRead);
    fetch();
}

void GitHubFeed::fetch()
{
    m_loading = true;
    github::fetchNotifications(this, m_key.token, m_key.count, m_key.withComments,
                               [this, request = ++m_request](const github::Answer &answer) {
                                   if (request == m_request)
                                       receive(answer);
                               });
    emit changed();
}

void GitHubFeed::receive(const github::Answer &answer)
{
    m_loading = false;
    m_error = answer.error;
    m_rejected = answer.rejected;
    if (m_error.isEmpty() || m_rejected)
        m_notifications = answer.notifications;
    if (m_rejected)
        m_profile.clear();
    emit changed();
}

void GitHubFeed::fetchProfile()
{
    if (std::exchange(m_profileRequest, m_request) == m_request)
        return;
    github::fetchProfile(this, m_key.token, [this](const QVariantMap &profile) {
        // Keep the last profile if the request failed
        if (profile.isEmpty() || m_rejected)
            return;
        m_profile = profile;
        emit changed();
    });
}

void GitHubFeed::markRead(const QString &id)
{
    github::markRead(m_key.token, id);
}

void GitHubFeed::markAllRead()
{
    github::markAllRead(m_key.token);
}

void GitHubFeed::setRead(const QString &token, const QString &id)
{
    if (token != m_key.token)
        return;
    for (GitHubNotification &notification : m_notifications) {
        if (id.isEmpty() || notification.id == id)
            notification.unread = false;
    }
    emit changed();
}
