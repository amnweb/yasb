#pragma once

#include "services/github/github_feed.h"
#include "services/github/github_sign_in.h"

#include <QStringList>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

// The GitHub notifications for a widget
class GitHubNotifications : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // If it is empty, the account from the popup is used
    Q_PROPERTY(QString token MEMBER m_token WRITE setToken NOTIFY settingsChanged)
    // In milliseconds, from one minute to one hour
    Q_PROPERTY(int updateInterval MEMBER m_updateInterval WRITE setUpdateInterval NOTIFY settingsChanged)
    // Up to 100
    Q_PROPERTY(int maxNotifications MEMBER m_maxNotifications WRITE setMaxNotifications NOTIFY settingsChanged)
    Q_PROPERTY(bool onlyUnread MEMBER m_onlyUnread WRITE setOnlyUnread NOTIFY settingsChanged)
    // For example mention. If it is empty, all are shown.
    Q_PROPERTY(QStringList reasonFilters MEMBER m_reasonFilters WRITE setReasonFilters NOTIFY settingsChanged)
    Q_PROPERTY(bool showCommentCount MEMBER m_showCommentCount WRITE setShowCommentCount NOTIFY settingsChanged)
    // Whether to load the profile as well
    Q_PROPERTY(bool showProfile MEMBER m_showProfile WRITE setShowProfile NOTIFY settingsChanged)

    // Sorted from newest to oldest, in the format of GitHubNotification::toVariant()
    Q_PROPERTY(QVariantList notifications READ notifications NOTIFY dataChanged)
    // Only counts notifications that match reasonFilters
    Q_PROPERTY(int unreadCount READ unreadCount NOTIFY dataChanged)
    // The result of github::fetchProfile, or empty
    Q_PROPERTY(QVariantMap profile READ profile NOTIFY profileChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    // True if there is no token or GitHub rejected the one from the sign-in
    Q_PROPERTY(bool needsSignIn READ needsSignIn NOTIFY stateChanged)
    Q_PROPERTY(bool authBusy READ authBusy NOTIFY authChanged)
    Q_PROPERTY(QString authCode READ authCode NOTIFY authChanged)

public:
    explicit GitHubNotifications(QObject *parent = nullptr);
    ~GitHubNotifications() override;

    void setToken(const QString &token);
    void setUpdateInterval(int interval);
    void setMaxNotifications(int count);
    void setOnlyUnread(bool only);
    void setReasonFilters(const QStringList &reasons);
    void setShowCommentCount(bool show);
    void setShowProfile(bool show);

    QVariantList notifications() const { return m_notifications; }
    int unreadCount() const { return m_unreadCount; }
    QVariantMap profile() const { return m_profile; }
    bool loading() const { return m_state.loading; }
    QString error() const { return m_state.error; }
    bool needsSignIn() const { return m_state.needsSignIn; }
    bool authBusy() const { return m_signIn.isBusy(); }
    QString authCode() const { return m_signIn.code(); }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void markRead(const QString &id);
    // If reasonFilters is set, only the shown notifications are marked
    Q_INVOKABLE void markAllRead();
    Q_INVOKABLE void openNotification(const QString &id);
    Q_INVOKABLE void signIn() { m_signIn.start(); }
    Q_INVOKABLE void cancelSignIn() { m_signIn.cancel(); }
    Q_INVOKABLE void openSignInPage();
    Q_INVOKABLE void copyCode();

Q_SIGNALS:
    void dataChanged();
    void profileChanged();
    void stateChanged();
    void settingsChanged();
    void authChanged();

private:
    struct State
    {
        bool loading = false;
        QString error;
        bool needsSignIn = true;

        bool operator==(const State &) const = default;
    };

    template<typename T>
    bool change(T &setting, const T &value);
    // Returns whether this has started a request
    bool join();
    void publish();

    QString m_token;
    int m_updateInterval = 300'000;
    int m_maxNotifications = 50;
    bool m_onlyUnread = false;
    QStringList m_reasonFilters;
    bool m_showCommentCount = true;
    bool m_showProfile = false;

    QTimer m_join;
    GitHubFeed::Key m_joined;
    // Null if there is no token
    std::shared_ptr<GitHubFeed> m_feed;
    bool m_usesSignIn = false;
    GitHubSignIn m_signIn;

    QVariantList m_notifications;
    int m_unreadCount = 0;
    QVariantMap m_profile;
    State m_state;
};
