#pragma once

#include "services/github/github_notification.h"

#include <QList>
#include <QObject>

#include <functional>

// Requests to GitHub. They are asynchronous and called on the GUI thread. If the owner is destroyed, the result is
// dropped.
namespace github {

struct Answer
{
    QList<GitHubNotification> notifications;
    // The message for the user, or an empty string
    QString error;
    // True if GitHub rejected the token
    bool rejected = false;
};

// Loads the newest notifications, both read and unread, with the state of their issues and pull requests
void fetchNotifications(QObject *owner, const QString &token, int count, bool withComments,
                        std::function<void(const Answer &)> done);
// {login, name, bio, avatarUrl, url, followers, repositories, contributions, pullRequests, days: [{date, count,
// level}]}. level is between 0 and 4. Empty if the request failed.
void fetchProfile(QObject *owner, const QString &token, std::function<void(const QVariantMap &)> done);
// These two requests continue if the widget is destroyed, and notify all Reads objects
void markRead(const QString &token, const QString &id);
void markAllRead(const QString &token);

// Tells everyone who shows notifications when some of them were marked as read
class Reads : public QObject
{
    Q_OBJECT

public:
    static Reads &instance();

Q_SIGNALS:
    // If id is empty, all notifications were marked
    void marked(const QString &token, const QString &id);

private:
    using QObject::QObject;
};

// Whether the URL belongs to GitHub. Other pages are not opened.
bool isPage(const QUrl &url);

// The URL of GitHub or of the server used in tests
QString apiServer();
QString webServer();
void setServer(const QString &url);

} // namespace github
