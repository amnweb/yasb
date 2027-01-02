#include "services/github/github_api.h"

#include "services/common/http.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

namespace {

using github::Answer;
using Notifications = QList<GitHubNotification>;

constexpr int TIMEOUT = 15'000;
constexpr int LARGEST_PAGE = 50;
constexpr char PROFILE_QUERY[] = R"({
  viewer {
    login name bio avatarUrl url
    followers { totalCount }
    repositories(ownerAffiliations: OWNER, privacy: PUBLIC) { totalCount }
    contributionsCollection {
      totalPullRequestContributions
      contributionCalendar {
        totalContributions
        weeks { contributionDays { date contributionCount contributionLevel } }
      }
    }
  }
})";
constexpr QLatin1StringView LEVELS[] = {"NONE"_L1, "FIRST_QUARTILE"_L1, "SECOND_QUARTILE"_L1, "THIRD_QUARTILE"_L1,
                                        "FOURTH_QUARTILE"_L1};

QString testServer;

QNetworkRequest requestFor(const QUrl &url, const QString &token)
{
    QNetworkRequest request(url);
    request.setTransferTimeout(TIMEOUT);
    // Don't follow redirects to another server, because it would receive the token
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    request.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_s);
    return request;
}

QString errorOf(const http::Reply &reply)
{
    if (reply.error.isEmpty())
        return {};
    if (reply.status != 0)
        return u"GitHub returned HTTP %1."_s.arg(reply.status);
    return reply.timedOut ? u"GitHub took too long to respond."_s : u"Could not connect to GitHub."_s;
}

void logFailure(const QString &what, const http::Reply &reply)
{
    if (!reply.error.isEmpty())
        qWarning().noquote() << what << "-" << reply.error;
}

// data is empty if the request failed. GitHub also returns partial data if some of it isn't available, for example a
// repository the user can no longer access.
void query(QObject *owner, const QString &token, const QString &text, std::function<void(const QJsonObject &)> done)
{
    http::send(owner, "POST", requestFor(github::apiServer() + u"/graphql"_s, token),
               QJsonDocument(QJsonObject{{u"query"_s, text}}).toJson(QJsonDocument::Compact),
               [done = std::move(done)](const http::Reply &reply) {
                   logFailure(u"GitHub did not answer a query"_s, reply);
                   const QJsonObject answer = QJsonDocument::fromJson(reply.body).object();
                   for (const QJsonValue error : answer[u"errors"].toArray()) {
                       // Normal for a private repository, because the sign-in only gives access to notifications
                       if (error[u"type"] == u"NOT_FOUND"_s)
                           continue;
                       qWarning().noquote() << "GitHub answered a query with an error:" << error[u"message"].toString();
                       break;
                   }
                   done(answer[u"data"].toObject());
               });
}

// The query for an issue, pull request or discussion, and the name of its field in the result
struct Question
{
    QString field;
    QString values;
};

Question questionFor(const QString &type, bool withComments)
{
    const QString comments = withComments ? u" comments { totalCount }"_s : QString();
    if (type == u"Issue")
        return {u"issue"_s, u"state"_s + comments};
    if (type == u"PullRequest")
        return {u"pullRequest"_s, u"state mergedAt isDraft"_s + comments
                                      + (withComments ? u" reviewThreads { totalCount }"_s : QString())};
    if (type == u"Discussion")
        return {u"discussion"_s, u"isAnswered"_s + comments};
    return {};
}

void addState(GitHubNotification &notification, const QJsonObject &subject)
{
    if (subject.isEmpty())
        return;
    const auto flag = [&subject](const QString &name) {
        const QJsonValue value = subject[name];
        return value.isBool() ? std::optional(value.toBool()) : std::nullopt;
    };
    notification.state = subject[u"state"].toString().toLower();
    notification.isMerged = subject[u"mergedAt"].isString();
    notification.isDraft = flag(u"isDraft"_s);
    notification.isAnswered = flag(u"isAnswered"_s);
    if (subject.contains(u"comments"))
        notification.comments = subject[u"comments"][u"totalCount"].toInt()
                                + subject[u"reviewThreads"][u"totalCount"].toInt();
}

// The list of notifications doesn't contain the state, so request all of them with one query. If it fails, the state
// stays unknown.
void addStates(QObject *owner, const QString &token, Notifications notifications, bool withComments,
               std::function<void(const Answer &)> done)
{
    QString parts;
    for (qsizetype index = 0; index < notifications.size(); ++index) {
        const auto &subject = notifications[index].subject;
        const Question question = questionFor(notifications[index].type, withComments);
        if (subject && !question.field.isEmpty())
            parts += uR"(n%1: repository(owner: "%2", name: "%3") { %4(number: %5) { %6 } })"_s.arg(index)
                         .arg(subject->owner, subject->repository, question.field)
                         .arg(subject->number)
                         .arg(question.values)
                     + u'\n';
    }
    if (parts.isEmpty())
        return done({notifications});
    query(owner, token, u"query {\n%1}"_s.arg(parts),
          [notifications, withComments, done = std::move(done)](const QJsonObject &data) mutable {
              for (qsizetype index = 0; index < notifications.size(); ++index) {
                  GitHubNotification &notification = notifications[index];
                  const QString field = questionFor(notification.type, withComments).field;
                  addState(notification, data[u"n%1"_s.arg(index)][field].toObject());
              }
              done({notifications});
          });
}

// Returns the URL of the next page from the Link header, or an empty URL
QUrl nextPage(const http::Reply &reply)
{
    static const QRegularExpression next(uR"re(<([^>]+)>[^,]*;\s*rel="next")re"_s);
    const QString url = next.match(QString::fromLatin1(reply.headers.combinedValue("Link"))).captured(1);
    return url.startsWith(github::apiServer() + u'/') ? QUrl(url) : QUrl();
}

void fetchPages(QObject *owner, const QString &token, const QUrl &page, int count, Notifications notifications,
                std::function<void(const Answer &)> done)
{
    http::send(owner, "GET", requestFor(page, token), {},
               [=, done = std::move(done)](const http::Reply &reply) mutable {
                   if (const QString error = errorOf(reply); !error.isEmpty()) {
                       logFailure(u"Could not fetch the notifications of GitHub"_s, reply);
                       return done({{}, error, reply.status == 401});
                   }
                   const QJsonDocument answer = QJsonDocument::fromJson(reply.body);
                   if (!answer.isArray())
                       return done({{}, u"Could not fetch GitHub notifications."_s});
                   for (const QJsonValue &entry : answer.array())
                       notifications.append(GitHubNotification::from(entry.toObject()));
                   const QUrl next = nextPage(reply);
                   if (next.isEmpty() || notifications.size() >= count)
                       return done({notifications.first(std::min<qsizetype>(count, notifications.size()))});
                   fetchPages(owner, token, next, count, notifications, std::move(done));
               });
}

} // namespace

void github::fetchNotifications(QObject *owner, const QString &token, int count, bool withComments,
                                std::function<void(const Answer &)> done)
{
    const QUrl first(apiServer()
                     + u"/notifications?all=true&participating=false&per_page=%1"_s.arg(std::min(count, LARGEST_PAGE)));
    fetchPages(owner, token, first, count, {}, [=, done = std::move(done)](const Answer &answer) {
        if (answer.error.isEmpty())
            addStates(owner, token, answer.notifications, withComments, done);
        else
            done(answer);
    });
}

void github::fetchProfile(QObject *owner, const QString &token, std::function<void(const QVariantMap &)> done)
{
    query(owner, token, QString::fromLatin1(PROFILE_QUERY), [done = std::move(done)](const QJsonObject &data) {
        const QJsonObject viewer = data[u"viewer"].toObject();
        if (viewer.isEmpty())
            return done({});
        const QJsonObject year = viewer[u"contributionsCollection"].toObject();
        const QJsonObject calendar = year[u"contributionCalendar"].toObject();
        QVariantList days;
        for (const QJsonValue &week : calendar[u"weeks"].toArray()) {
            for (const QJsonValue &day : week[u"contributionDays"].toArray()) {
                const auto *level = std::ranges::find(LEVELS, day[u"contributionLevel"].toString());
                days.append(QVariantMap{{u"date"_s, day[u"date"].toString()},
                                        {u"count"_s, day[u"contributionCount"].toInt()},
                                        {u"level"_s, level == std::end(LEVELS) ? 0 : int(level - LEVELS)}});
            }
        }
        const QString login = viewer[u"login"].toString();
        done({
            {u"login"_s, login},
            {u"name"_s, viewer[u"name"].toString().isEmpty() ? login : viewer[u"name"].toString()},
            {u"bio"_s, viewer[u"bio"].toString()},
            {u"avatarUrl"_s, viewer[u"avatarUrl"].toString()},
            {u"url"_s, viewer[u"url"].toString()},
            {u"followers"_s, viewer[u"followers"][u"totalCount"].toInt()},
            {u"repositories"_s, viewer[u"repositories"][u"totalCount"].toInt()},
            {u"contributions"_s, calendar[u"totalContributions"].toInt()},
            {u"pullRequests"_s, year[u"totalPullRequestContributions"].toInt()},
            {u"days"_s, days},
        });
    });
}

github::Reads &github::Reads::instance()
{
    static auto *reads = new Reads(QCoreApplication::instance());
    return *reads;
}

void github::markRead(const QString &token, const QString &id)
{
    emit Reads::instance().marked(token, id);
    http::send(
        qApp, "PATCH", requestFor(apiServer() + u"/notifications/threads/"_s + id, token), {},
        [](const http::Reply &reply) { logFailure(u"Could not mark a notification of GitHub as read"_s, reply); });
}

void github::markAllRead(const QString &token)
{
    emit Reads::instance().marked(token, {});
    const QJsonObject body{{u"last_read_at"_s, QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}};
    http::send(qApp, "PUT", requestFor(apiServer() + u"/notifications"_s, token),
               QJsonDocument(body).toJson(QJsonDocument::Compact), [](const http::Reply &reply) {
                   logFailure(u"Could not mark the notifications of GitHub as read"_s, reply);
               });
}

bool github::isPage(const QUrl &url)
{
    return url.scheme() == u"https" && url.host() == u"github.com";
}

QString github::apiServer()
{
    return testServer.isEmpty() ? u"https://api.github.com"_s : testServer;
}

QString github::webServer()
{
    return testServer.isEmpty() ? u"https://github.com"_s : testServer;
}

void github::setServer(const QString &url)
{
    testServer = url;
}
