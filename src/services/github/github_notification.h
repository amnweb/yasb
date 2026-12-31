#pragma once

#include <QJsonObject>
#include <QString>
#include <QVariantMap>

#include <optional>

struct GitHubNotification
{
    // The issue, pull request or discussion whose state is requested
    struct Subject
    {
        QString owner;
        QString repository;
        qint64 number = 0;
    };

    QString id;
    // Includes the owner, for example amnweb/yasb
    QString repository;
    QString title;
    // For example Issue, PullRequest, Discussion, Release or CheckSuite
    QString type;
    // The URL of the page on GitHub
    QString url;
    bool unread = false;
    // Why the user received it, for example mention
    QString reason;
    QString updatedAt;

    std::optional<Subject> subject;
    // The state of an issue or pull request, for example open. If it is empty, the state is unknown and the next
    // members are not set.
    QString state;
    bool isMerged = false;
    std::optional<bool> isDraft;
    std::optional<bool> isAnswered;
    std::optional<int> comments;

    // Creates a notification from an entry in GitHub's response
    static GitHubNotification from(const QJsonObject &entry);

    // The name of an icon and its description
    struct Status
    {
        QString key;
        QString label;
    };
    Status status() const;
    // The repository, reason and number of comments as a single line
    QString details() const;
    QVariantMap toVariant() const;
};
