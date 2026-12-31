#include "services/github/github_notification.h"

#include <QRegularExpression>

namespace {

QString pageOf(const QString &type, QString subject, const QJsonObject &repository)
{
    const QString page = repository[u"html_url"].toString();
    if (type == u"Release")
        return page + u"/releases"_s;
    // GitHub doesn't tell which check suite it is
    if (type == u"CheckSuite")
        return page + u"/actions"_s;
    if (type == u"Discussion" && subject.isEmpty())
        return page + u"/discussions"_s;
    if (subject.isEmpty() || (type != u"Issue" && type != u"PullRequest" && type != u"Discussion"))
        return page;
    subject.replace(u"api.github.com/repos"_s, u"github.com"_s);
    return type == u"PullRequest" ? subject.replace(u"/pulls/"_s, u"/pull/"_s) : subject;
}

std::optional<GitHubNotification::Subject> subjectOf(const QString &url)
{
    static const QRegularExpression address(uR"(/repos/([\w.-]+)/([\w.-]+)/[a-z]+/(\d+)/?$)"_s);
    const QRegularExpressionMatch match = address.match(url);
    if (!match.hasMatch())
        return std::nullopt;
    return GitHubNotification::Subject{match.captured(1), match.captured(2), match.captured(3).toLongLong()};
}

QString capitalized(const QString &text)
{
    return text.left(1).toUpper() + text.mid(1);
}

} // namespace

GitHubNotification GitHubNotification::from(const QJsonObject &entry)
{
    const QJsonObject subject = entry[u"subject"].toObject(), repository = entry[u"repository"].toObject();
    const QString type = subject[u"type"].toString(), url = subject[u"url"].toString();
    return {
        .id = entry[u"id"].toString(),
        .repository = repository[u"full_name"].toString(),
        .title = subject[u"title"].toString(),
        .type = type,
        .url = pageOf(type, url, repository),
        .unread = entry[u"unread"].toBool(),
        .reason = entry[u"reason"].toString(),
        .updatedAt = entry[u"updated_at"].toString(),
        .subject = subjectOf(url),
    };
}

GitHubNotification::Status GitHubNotification::status() const
{
    const bool isOpen = state == u"open", isClosed = state == u"closed";
    if (type == u"Issue") {
        if (isOpen || isClosed)
            return {u"issue-"_s + state, capitalized(state) + u" issue"_s};
        return {u"issue"_s, u"Issue"_s};
    }
    if (type == u"PullRequest") {
        if (isMerged || state == u"merged")
            return {u"pr-merged"_s, u"Merged pull request"_s};
        if (isClosed)
            return {u"pr-closed"_s, u"Closed pull request"_s};
        if (isDraft.value_or(false))
            return {u"pr-draft"_s, u"Draft pull request"_s};
        if (isOpen)
            return {u"pr-open"_s, u"Open pull request"_s};
        return {u"pr"_s, u"Pull request"_s};
    }
    if (type == u"Discussion")
        return isAnswered.value_or(false) ? Status{u"discussion-answered"_s, u"Answered discussion"_s}
                                          : Status{u"discussion"_s, u"Discussion"_s};
    if (type == u"Release")
        return {u"release"_s, u"Release"_s};
    if (type == u"CheckSuite")
        return {u"checks"_s, u"Checks · result unavailable"_s};
    return {u"unknown"_s, (type.isEmpty() ? u"Notification"_s : type) + u" · status unavailable"_s};
}

QString GitHubNotification::details() const
{
    static const QHash<QString, QString> reasons{
        {u"review_requested"_s, u"Review requested"_s}, {u"mention"_s, u"Mentioned"_s},
        {u"team_mention"_s, u"Team mention"_s},         {u"assign"_s, u"Assigned"_s},
        {u"ci_activity"_s, u"CI activity"_s},
    };
    QStringList parts{repository, reasons.value(reason, QString(reason).replace(u'_', u' '))};
    if (comments)
        parts.append(*comments == 1 ? u"1 comment"_s : u"%1 comments"_s.arg(*comments));
    parts.removeAll(QString());
    return parts.join(u" · "_s);
}

QVariantMap GitHubNotification::toVariant() const
{
    const Status shown = status();
    QVariantMap map{
        {u"id"_s, id},
        {u"repository"_s, repository},
        {u"title"_s, title},
        {u"type"_s, type},
        {u"url"_s, url},
        {u"unread"_s, unread},
        {u"reason"_s, reason},
        {u"updated_at"_s, updatedAt},
        {u"comment_count"_s, comments ? QVariant(*comments) : QVariant::fromValue(nullptr)},
        {u"statusKey"_s, shown.key},
        {u"statusLabel"_s, shown.label},
        {u"details"_s, details()},
    };
    if (type == u"Issue" && !state.isEmpty())
        map[u"issue_state"_s] = state;
    if (type == u"PullRequest" && !state.isEmpty()) {
        map[u"pull_request_state"_s] = state;
        map[u"pull_request_is_merged"_s] = isMerged;
    }
    if (isDraft)
        map[u"pull_request_is_draft"_s] = *isDraft;
    if (isAnswered)
        map[u"discussion_is_answered"_s] = *isAnswered;
    return map;
}
