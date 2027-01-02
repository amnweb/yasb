#pragma once

#include "services/github/github_api.h"

#include <QTimer>

// The notifications of an account. They are loaded periodically and shared by all widgets with the same account.
class GitHubFeed : public QObject
{
    Q_OBJECT

public:
    struct Key
    {
        QString token;
        int count = 0;
        bool withComments = false;
        // In ms
        int interval = 0;

        auto operator<=>(const Key &) const = default;
    };

    explicit GitHubFeed(const Key &key);

    // Sorted from newest to oldest. If a request fails, the previous ones are kept, unless GitHub rejected the token.
    const QList<GitHubNotification> &notifications() const { return m_notifications; }
    // The result of github::fetchProfile, or empty
    const QVariantMap &profile() const { return m_profile; }
    bool isLoading() const { return m_loading; }
    QString error() const { return m_error; }
    bool isRejected() const { return m_rejected; }

    void fetch();
    // Loads the profile. If several widgets call this, it is only loaded once per update.
    void fetchProfile();
    void markRead(const QString &id);
    void markAllRead();

Q_SIGNALS:
    void changed();

private:
    void receive(const github::Answer &answer);
    void setRead(const QString &token, const QString &id);

    const Key m_key;
    QList<GitHubNotification> m_notifications;
    QVariantMap m_profile;
    bool m_loading = false;
    QString m_error;
    bool m_rejected = false;
    // Results of earlier requests are ignored
    int m_request = 0;
    int m_profileRequest = 0;
    QTimer m_next;
};
