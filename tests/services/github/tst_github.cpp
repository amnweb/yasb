#include "core/paths.h"
#include "services/github/github_account.h"
#include "services/github/github_notifications.h"
#include "support/fake_http.h"
#include "support/testing.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QJsonArray>

namespace {

using testkit::HttpRequest;
using testkit::HttpResponse;

const QString TOKEN = u"configured-token"_s;

QJsonObject entry(const QString &id, const QString &type, const QString &path, const QString &reason,
                  bool unread = true)
{
    const QString subject = path.isEmpty() ? QString() : u"https://api.github.com/repos/owner/repo/"_s + path;
    return {{u"id"_s, id},
            {u"unread"_s, unread},
            {u"reason"_s, reason},
            {u"updated_at"_s, u"2026-10-29T08:00:00Z"_s},
            {u"subject"_s, QJsonObject{{u"title"_s, u"Title "_s + id},
                                       {u"type"_s, type},
                                       {u"url"_s, path.isEmpty() ? QJsonValue() : QJsonValue(subject)}}},
            {u"repository"_s,
             QJsonObject{{u"full_name"_s, u"owner/repo"_s}, {u"html_url"_s, u"https://github.com/owner/repo"_s}}}};
}

QJsonObject total(int count)
{
    return {{u"totalCount"_s, count}};
}

QJsonObject viewer()
{
    const auto week = [](const QString &date, int count, const QString &level) {
        return QJsonObject{{u"contributionDays"_s,
                            QJsonArray{QJsonObject{
                                {u"date"_s, date}, {u"contributionCount"_s, count}, {u"contributionLevel"_s, level}}}}};
    };
    return {{u"login"_s, u"octocat"_s},
            {u"name"_s, QJsonValue()},
            {u"bio"_s, QJsonValue()},
            {u"avatarUrl"_s, u"https://avatars.githubusercontent.com/u/583231"_s},
            {u"url"_s, u"https://github.com/octocat"_s},
            {u"followers"_s, total(12)},
            {u"repositories"_s, total(1149)},
            {u"contributionsCollection"_s,
             QJsonObject{{u"totalPullRequestContributions"_s, 2},
                         {u"contributionCalendar"_s,
                          QJsonObject{{u"totalContributions"_s, 5},
                                      {u"weeks"_s, QJsonArray{week(u"2026-10-28"_s, 0, u"NONE"_s),
                                                              week(u"2026-10-29"_s, 5, u"SECOND_QUARTILE"_s)}}}}}}};
}

GitHubNotification notification(const QString &type, const QString &state = {})
{
    return {.repository = u"owner/repo"_s, .type = type, .reason = u"review_requested"_s, .state = state};
}

QStringList ids(const GitHubNotifications &widget)
{
    QStringList ids;
    for (const QVariant &item : widget.notifications())
        ids.append(item.toMap()[u"id"_s].toString());
    return ids;
}

} // namespace

class TestGitHub : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_home.emplace();
        m_list = {entry(u"1"_s, u"PullRequest"_s, u"pulls/1"_s, u"review_requested"_s),
                  entry(u"2"_s, u"Issue"_s, u"issues/2"_s, u"mention"_s)};
        m_states = {
            {u"n0"_s, QJsonObject{{u"pullRequest"_s, QJsonObject{{u"state"_s, u"MERGED"_s},
                                                                 {u"mergedAt"_s, u"2026-10-29T08:00:00Z"_s},
                                                                 {u"isDraft"_s, false},
                                                                 {u"comments"_s, total(2)},
                                                                 {u"reviewThreads"_s, total(1)}}}}},
            {u"n1"_s, QJsonObject{{u"issue"_s, QJsonObject{{u"state"_s, u"OPEN"_s}, {u"comments"_s, total(0)}}}}}};
        m_viewer = viewer();
        m_status = 200;
        m_answers.clear();
        m_opened.clear();
        m_server.emplace([this](const HttpRequest &request) { return answer(request); });
        github::setServer(m_server->url());
        GitHubSignIn::setSecond(std::chrono::milliseconds(2));
        QDesktopServices::setUrlHandler(u"https"_s, this, "open");
    }
    void cleanup()
    {
        // Destroy the feeds of this test before the next one starts
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QDesktopServices::unsetUrlHandler(u"https"_s);
        m_server.reset();
    }

    // Single notifications

    void aStatusHasAnIcon_data()
    {
        QTest::addColumn<GitHubNotification>("item");
        QTest::addColumn<QString>("key");
        QTest::addColumn<QString>("label");
        const auto row = [](const GitHubNotification &item, const char *key, const QString &label) {
            QTest::newRow(qPrintable(item.type + u' ' + label)) << item << QString::fromLatin1(key) << label;
        };
        const QString issue = u"Issue"_s, pull = u"PullRequest"_s, discussion = u"Discussion"_s;
        row(notification(issue, u"open"_s), "issue-open", u"Open issue"_s);
        row(notification(issue, u"closed"_s), "issue-closed", u"Closed issue"_s);
        row(notification(issue), "issue", u"Issue"_s);
        row(notification(pull, u"open"_s), "pr-open", u"Open pull request"_s);
        row(notification(pull, u"closed"_s), "pr-closed", u"Closed pull request"_s);
        GitHubNotification merged = notification(pull, u"closed"_s), draft = notification(pull, u"open"_s);
        merged.isMerged = true;
        draft.isDraft = true;
        row(merged, "pr-merged", u"Merged pull request"_s);
        row(draft, "pr-draft", u"Draft pull request"_s);
        row(notification(pull), "pr", u"Pull request"_s);
        GitHubNotification answered = notification(discussion), open = answered;
        answered.isAnswered = true;
        open.isAnswered = false;
        row(answered, "discussion-answered", u"Answered discussion"_s);
        row(open, "discussion", u"Discussion"_s);
        QTest::newRow("Discussion without a state") << notification(discussion) << u"discussion"_s << u"Discussion"_s;
        row(notification(u"Release"_s), "release", u"Release"_s);
        row(notification(u"CheckSuite"_s), "checks", u"Checks · result unavailable"_s);
        row(notification({}), "unknown", u"Notification · status unavailable"_s);
    }
    void aStatusHasAnIcon()
    {
        QFETCH(GitHubNotification, item);
        QFETCH(QString, key);
        QCOMPARE(item.status().key, key);
        QTEST(item.status().label, "label");
        QVERIFY(QFile::exists(paths::qmlDir() + u"/Yasb/Widgets/Github/icons/%1.svg"_s.arg(key)));
    }
    void theDetailsAreOneLine()
    {
        GitHubNotification item = notification(u"PullRequest"_s);
        QCOMPARE(item.details(), u"owner/repo · Review requested"_s);
        for (const auto &[count, text] : {std::pair(0, u"0 comments"_s), {1, u"1 comment"_s}, {3, u"3 comments"_s}}) {
            item.comments = count;
            QCOMPARE(item.details(), u"owner/repo · Review requested · "_s + text);
        }
        item.reason = u"state_change"_s;
        QCOMPARE(item.details(), u"owner/repo · state change · 3 comments"_s);
    }
    void eachTypeHasItsPage_data()
    {
        QTest::addColumn<QString>("type");
        QTest::addColumn<QString>("path");
        QTest::addColumn<QString>("page");
        QTest::newRow("pull request") << u"PullRequest"_s << u"pulls/1"_s << u"/pull/1"_s;
        QTest::newRow("issue") << u"Issue"_s << u"issues/2"_s << u"/issues/2"_s;
        QTest::newRow("discussion") << u"Discussion"_s << u"discussions/3"_s << u"/discussions/3"_s;
        QTest::newRow("unnamed discussion") << u"Discussion"_s << QString() << u"/discussions"_s;
        QTest::newRow("release") << u"Release"_s << u"releases/4"_s << u"/releases"_s;
        QTest::newRow("checks") << u"CheckSuite"_s << QString() << u"/actions"_s;
        QTest::newRow("other") << u"Commit"_s << u"commits/5"_s << QString();
        QTest::newRow("no subject") << u"Issue"_s << QString() << QString();
    }
    void eachTypeHasItsPage()
    {
        QFETCH(QString, type);
        QFETCH(QString, path);
        QFETCH(QString, page);
        QCOMPARE(GitHubNotification::from(entry(u"1"_s, type, path, {})).url,
                 u"https://github.com/owner/repo"_s + page);
    }

    // Requests to GitHub

    void theListComesWithStates()
    {
        GitHubNotifications widget;
        widget.setToken(TOKEN);
        QTRY_VERIFY(isDone(widget));
        QCOMPARE(widget.unreadCount(), 2);
        QCOMPARE(widget.error(), QString());
        QVERIFY(!widget.needsSignIn());
        const QVariantMap pull = widget.notifications()[0].toMap(), issue = widget.notifications()[1].toMap();
        QCOMPARE(pull[u"title"_s], u"Title 1"_s);
        QCOMPARE(pull[u"url"_s], u"https://github.com/owner/repo/pull/1"_s);
        QCOMPARE(pull[u"statusKey"_s], u"pr-merged"_s);
        QCOMPARE(pull[u"pull_request_state"_s], u"merged"_s);
        QVERIFY(pull[u"pull_request_is_merged"_s].toBool());
        QCOMPARE(pull[u"comment_count"_s], 3);
        QCOMPARE(issue[u"issue_state"_s], u"open"_s);
        QCOMPARE(issue[u"details"_s], u"owner/repo · Mentioned · 0 comments"_s);

        const QList<HttpRequest> &sent = m_server->requests;
        QCOMPARE(sent.size(), 2);
        QCOMPARE(sent[0].headers["authorization"], "Bearer " + TOKEN.toUtf8());
        QCOMPARE(sent[0].query(u"all"_s), u"true"_s);
        QCOMPARE(sent[0].query(u"per_page"_s), u"50"_s);
        const QString query = sent[1].json()[u"query"_s].toString();
        QVERIFY2(query.contains(uR"(n0: repository(owner: "owner", name: "repo") { pullRequest(number: 1))"_s),
                 qPrintable(query));
        QVERIFY(query.contains(u"issue(number: 2) { state comments"_s));
    }
    void withoutCommentsNoneAreAskedFor()
    {
        GitHubNotifications widget;
        widget.setToken(TOKEN);
        widget.setShowCommentCount(false);
        QTRY_VERIFY(isDone(widget));
        QVERIFY(!m_server->requests[1].json()[u"query"_s].toString().contains(u"omments"_s));
    }
    void withoutStatesTheListStillComes()
    {
        // Only the second error is worth a warning
        testkit::expectLog(QtWarningMsg, u"error: Something went wrong"_s);
        m_answers[u"/graphql"_s] = HttpResponse::json(
            {{u"errors"_s, QJsonArray{QJsonObject{{u"type"_s, u"NOT_FOUND"_s},
                                                  {u"message"_s, u"Could not resolve to a Repository"_s}},
                                      QJsonObject{{u"message"_s, u"Something went wrong"_s}}}},
             {u"data"_s, QJsonObject{{u"n0"_s, QJsonValue()}, {u"n1"_s, m_states[u"n1"_s]}}}});
        GitHubNotifications widget;
        widget.setToken(TOKEN);
        QTRY_VERIFY(isDone(widget));
        QCOMPARE(widget.error(), QString());
        const QVariantMap first = widget.notifications()[0].toMap();
        QCOMPARE(first[u"statusKey"_s], u"pr"_s);
        QVERIFY(first[u"comment_count"_s].isNull());
        // The other parts of the response are still used
        QCOMPARE(widget.notifications()[1].toMap()[u"statusKey"_s], u"issue-open"_s);
    }
    void morePagesAreFetchedUpToTheMaximum()
    {
        const auto page = [](int first, int count) {
            QJsonArray list;
            for (int id = first; id < first + count; ++id)
                list.append(entry(QString::number(id), u"Release"_s, {}, u"subscribed"_s));
            return QJsonDocument(list).toJson();
        };
        const auto next = [this](const QString &server) {
            return QByteArray("Link: <https://x/?page=1>; rel=\"prev\", <") + server.toUtf8()
                   + "/more?page=2>; rel=\"next\", <https://x/?page=9>; rel=\"last\"";
        };
        m_answers[u"/notifications"_s] = {200, page(0, 50), {next(m_server->url())}};
        m_answers[u"/more"_s] = {200, page(50, 50), {next(m_server->url())}};
        GitHubNotifications widget;
        widget.setToken(TOKEN);
        widget.setMaxNotifications(70);
        QTRY_VERIFY(isDone(widget));
        QCOMPARE(widget.notifications().size(), 70);
        QCOMPARE(m_server->requests.size(), 2);

        // The token isn't sent to other servers
        m_answers[u"/notifications"_s].headers = {next(u"https://example.com"_s)};
        widget.refresh();
        QTRY_VERIFY(isDone(widget));
        QCOMPARE(widget.notifications().size(), 50);
    }

    // Errors

    void aFailedRefreshKeepsTheNotifications()
    {
        testkit::expectLog(QtWarningMsg, u"Could not fetch the notifications of GitHub"_s);
        GitHubNotifications widget;
        widget.setToken(TOKEN);
        QTRY_VERIFY(isDone(widget));
        m_status = 502;
        widget.refresh();
        QVERIFY(widget.loading());
        QTRY_VERIFY(isDone(widget));
        QCOMPARE(widget.error(), u"GitHub returned HTTP 502."_s);
        QCOMPARE(widget.notifications().size(), 2);
        m_status = 200;
        m_list = {};
        widget.refresh();
        QTRY_VERIFY(isDone(widget));
        QCOMPARE(widget.error(), QString());
        QVERIFY(widget.notifications().isEmpty());
    }
    void noConnectionIsTold()
    {
        testkit::expectLog(QtWarningMsg, u"Could not fetch the notifications of GitHub"_s);
        m_server.reset();
        GitHubNotifications widget;
        widget.setToken(TOKEN);
        QTRY_COMPARE_WITH_TIMEOUT(widget.error(), u"Could not connect to GitHub."_s, 10000);
    }
    void anAnswerThatIsNoListIsTold()
    {
        m_answers[u"/notifications"_s] = {200, "<html>"};
        GitHubNotifications widget;
        widget.setToken(TOKEN);
        QTRY_COMPARE(widget.error(), u"Could not fetch GitHub notifications."_s);
    }
    void aRejectedTokenHasToBeChanged()
    {
        testkit::expectLog(QtWarningMsg, u"Could not fetch the notifications of GitHub"_s);
        GitHubNotifications widget;
        widget.setToken(TOKEN);
        widget.setShowProfile(true);
        QTRY_VERIFY(isDone(widget) && !widget.profile().isEmpty());
        m_status = 401;
        widget.refresh();
        QTRY_COMPARE(widget.error(), u"GitHub rejected the token. Update or remove it."_s);
        QVERIFY(!widget.needsSignIn());
        QVERIFY(widget.notifications().isEmpty() && widget.profile().isEmpty());
    }
    void aRejectedSignInAsksForAnother()
    {
        testkit::expectLog(QtWarningMsg, u"Could not fetch the notifications of GitHub"_s);
        GitHubAccount::instance().setToken(u"saved-token"_s);
        m_status = 401;
        GitHubNotifications widget;
        QTRY_COMPARE(widget.error(), u"GitHub signed YASB out. Sign in again."_s);
        QVERIFY(widget.needsSignIn());
    }
    void theAnswerForAnOldTokenIsDropped()
    {
        GitHubNotifications widget;
        m_answers[u"/notifications"_s] = {0};
        widget.setToken(u"old-token"_s);
        QTRY_COMPARE(m_server->requests.size(), 1);
        m_answers.clear();
        widget.setToken(u"new-token"_s);
        QTRY_VERIFY(isDone(widget));
        QCOMPARE(tokens(), QStringList({u"old-token"_s, u"new-token"_s}));
        QCOMPARE(ids(widget), QStringList({u"1"_s, u"2"_s}));
    }

    // Tokens

    void withoutATokenNothingIsFetched()
    {
        GitHubNotifications widget;
        QTest::qWait(20);
        QVERIFY(widget.needsSignIn() && !widget.loading());
        QVERIFY(m_server->requests.isEmpty());
        widget.refresh();
        widget.markRead(u"1"_s);
        widget.markAllRead();
        widget.openNotification(u"1"_s);
        QTest::qWait(20);
        QVERIFY(m_server->requests.isEmpty() && m_opened.isEmpty());
    }
    void aTokenInTheSettingsComesFirst_data()
    {
        QTest::addColumn<QString>("setting");
        QTest::addColumn<QString>("used");
        QTest::newRow("none") << QString() << u"saved-token"_s;
        QTest::newRow("spaces") << u"  "_s << u"saved-token"_s;
        QTest::newRow("one") << u" config-token "_s << u"config-token"_s;
    }
    void aTokenInTheSettingsComesFirst()
    {
        QFETCH(QString, setting);
        QFETCH(QString, used);
        GitHubAccount::instance().setToken(u"saved-token"_s);
        GitHubNotifications widget;
        widget.setToken(setting);
        QTRY_VERIFY(isDone(widget));
        QCOMPARE(tokens(), QStringList{used});
    }
    void aSavedTokenIsEncrypted()
    {
        GitHubAccount::instance().setToken(u"gho_secret"_s);
        const QByteArray saved = testkit::read(paths::appData(u"services/github/token"_s));
        QVERIFY(!saved.isEmpty() && !saved.contains("gho_secret"));
        QCOMPARE(GitHubAccount::instance().token(), u"gho_secret"_s);
    }

    // Data for the widgets

    void settingsStayInTheirLimits()
    {
        GitHubNotifications widget;
        const auto value = [&widget](const char *name) { return widget.property(name); };
        widget.setUpdateInterval(5);
        QCOMPARE(value("updateInterval"), 60000);
        widget.setUpdateInterval(99999999);
        QCOMPARE(value("updateInterval"), 3600000);
        widget.setMaxNotifications(0);
        QCOMPARE(value("maxNotifications"), 1);
        widget.setMaxNotifications(500);
        QCOMPARE(value("maxNotifications"), 100);
    }
    void markingReadUpdatesTheFilteredView()
    {
        GitHubNotifications widget;
        widget.setToken(TOKEN);
        widget.setOnlyUnread(true);
        QTRY_VERIFY(isDone(widget));
        widget.markRead(u"1"_s);
        QCOMPARE(ids(widget), QStringList{u"2"_s});
        QCOMPARE(widget.unreadCount(), 1);
        QTRY_COMPARE(sent(u"PATCH"_s), QStringList{u"/notifications/threads/1"_s});
        widget.setOnlyUnread(false);
        QCOMPARE(ids(widget), QStringList({u"1"_s, u"2"_s}));
        QVERIFY(!widget.notifications()[0].toMap()[u"unread"_s].toBool());
    }
    void withReasonsOnlyTheShownOnesAreMarkedRead()
    {
        GitHubNotifications widget;
        widget.setToken(TOKEN);
        widget.setReasonFilters({u"Mention"_s, QString()});
        QTRY_VERIFY(isDone(widget));
        QCOMPARE(ids(widget), QStringList{u"2"_s});
        QCOMPARE(widget.unreadCount(), 1);
        widget.markAllRead();
        QTRY_COMPARE(sent(u"PATCH"_s), QStringList{u"/notifications/threads/2"_s});
        QVERIFY(sent(u"PUT"_s).isEmpty());
        widget.setReasonFilters({});
        QCOMPARE(widget.unreadCount(), 1);
    }
    void allBarsShareOneFetchAndWhatIsRead()
    {
        GitHubNotifications first, second;
        first.setToken(TOKEN);
        second.setToken(TOKEN);
        // Every widget has its own filters
        second.setOnlyUnread(true);
        QTRY_VERIFY(isDone(first) && isDone(second));
        QCOMPARE(tokens(), QStringList{TOKEN});
        first.markRead(u"1"_s);
        QCOMPARE(ids(second), QStringList{u"2"_s});
        second.markAllRead();
        QCOMPARE(first.unreadCount(), 0);
        QVERIFY(second.notifications().isEmpty());
        QTRY_COMPARE(sent(u"PUT"_s), QStringList{u"/notifications"_s});
        const auto all = std::ranges::find(m_server->requests, u"PUT"_s, &HttpRequest::method);
        QVERIFY(all->json().contains(u"last_read_at"_s));
    }
    void openingOneMarksItRead()
    {
        QJsonObject elsewhere = entry(u"3"_s, u"Commit"_s, {}, {});
        elsewhere[u"repository"_s] = QJsonObject{{u"html_url"_s, u"https://example.com/owner"_s}};
        m_list.append(elsewhere);
        GitHubNotifications widget;
        widget.setToken(TOKEN);
        QTRY_VERIFY(isDone(widget));
        widget.openNotification(u"2"_s);
        // Only pages on GitHub are opened
        widget.openNotification(u"3"_s);
        widget.openNotification(u"unknown"_s);
        QCOMPARE(m_opened, QList{QUrl(u"https://github.com/owner/repo/issues/2"_s)});
        QCOMPARE(widget.unreadCount(), 2);
        QTRY_COMPARE(sent(u"PATCH"_s), QStringList{u"/notifications/threads/2"_s});
        // The notification has already been read
        widget.openNotification(u"2"_s);
        QTest::qWait(20);
        QCOMPARE(sent(u"PATCH"_s).size(), 1);
        QCOMPARE(m_opened.size(), 2);
    }

    // Profile

    void theProfileIsFetchedOnceForThoseThatShowIt()
    {
        GitHubNotifications first, second, without;
        for (GitHubNotifications *widget : {&first, &second, &without})
            widget->setToken(TOKEN);
        first.setShowProfile(true);
        second.setShowProfile(true);
        QTRY_VERIFY(!first.profile().isEmpty() && !second.profile().isEmpty());
        QCOMPARE(profileRequests(), 1);
        const QVariantMap profile = first.profile();
        QCOMPARE(profile[u"login"_s], u"octocat"_s);
        QCOMPARE(profile[u"name"_s], u"octocat"_s);
        QCOMPARE(profile[u"bio"_s], QString());
        QCOMPARE(profile[u"followers"_s], 12);
        QCOMPARE(profile[u"repositories"_s], 1149);
        QCOMPARE(profile[u"contributions"_s], 5);
        QCOMPARE(profile[u"pullRequests"_s], 2);
        QCOMPARE(profile[u"days"_s].toList().at(1).toMap(),
                 QVariantMap({{u"date"_s, u"2026-10-29"_s}, {u"count"_s, 5}, {u"level"_s, 2}}));
        // Emitted after every update, but not for other changes
        without.markRead(u"1"_s);
        QTest::qWait(20);
        QCOMPARE(profileRequests(), 1);
        first.refresh();
        QTRY_COMPARE(profileRequests(), 2);
    }
    void aFailedProfileKeepsTheLastOne()
    {
        testkit::expectLog(QtWarningMsg, u"GitHub answered a query with an error"_s);
        GitHubNotifications widget;
        widget.setToken(TOKEN);
        widget.setShowProfile(true);
        QTRY_VERIFY(!widget.profile().isEmpty());
        m_viewer = {};
        widget.refresh();
        QTRY_COMPARE(profileRequests(), 2);
        QTest::qWait(20);
        QCOMPARE(widget.profile()[u"login"_s], u"octocat"_s);
        QCOMPARE(widget.error(), QString());
    }

    // Sign-in

    void aSignInReachesEveryWidget()
    {
        // Slow enough to see the code before the token arrives
        GitHubSignIn::setSecond(std::chrono::milliseconds(30));
        GitHubNotifications widget, other;
        m_polls = {{{u"error"_s, u"authorization_pending"_s}},
                   {{u"error"_s, u"slow_down"_s}},
                   {{u"access_token"_s, u"new-token"_s}}};
        widget.signIn();
        QVERIFY(widget.authBusy() && widget.authCode().isEmpty());
        QTRY_COMPARE(widget.authCode(), u"TEST-CODE"_s);
        widget.copyCode();
        QCOMPARE(QGuiApplication::clipboard()->text(), u"TEST-CODE"_s);
        widget.openSignInPage();
        QCOMPARE(m_opened, QList{QUrl(u"https://github.com/login/device"_s)});
        QTRY_VERIFY(isDone(widget) && isDone(other));
        QVERIFY(!widget.authBusy() && widget.authCode().isEmpty());
        QVERIFY(!widget.needsSignIn() && !other.needsSignIn());
        QCOMPARE(tokens(), QStringList{u"new-token"_s});
        const QUrlQuery form(QString::fromLatin1(m_server->requests[1].body));
        QCOMPARE(form.queryItemValue(u"device_code"_s), u"device"_s);
        QCOMPARE(form.queryItemValue(u"grant_type"_s, QUrl::FullyDecoded),
                 u"urn:ietf:params:oauth:grant-type:device_code"_s);
    }
    void aCancelledSignInSavesNoLateToken()
    {
        // Slow enough to cancel before the first poll after 5 of these seconds
        GitHubSignIn::setSecond(std::chrono::milliseconds(100));
        GitHubNotifications widget;
        m_polls = {{{u"access_token"_s, u"late-token"_s}}};
        widget.signIn();
        QTRY_COMPARE(widget.authCode(), u"TEST-CODE"_s);
        widget.cancelSignIn();
        QVERIFY(!widget.authBusy() && widget.authCode().isEmpty());
        QTest::qWait(600);
        QCOMPARE(m_polls.size(), 1);
        QCOMPARE(GitHubAccount::instance().token(), QString());
        QVERIFY(widget.needsSignIn());
    }
    void aSignInThatFailsSaysWhy_data()
    {
        QTest::addColumn<QString>("error");
        QTest::addColumn<QString>("shown");
        QTest::newRow("expired") << u"expired_token"_s << u"Device code expired.\nPlease try again."_s;
        QTest::newRow("denied") << u"access_denied"_s << u"Authorization was denied."_s;
        QTest::newRow("other") << u"unsupported"_s << u"Authorization failed: unsupported"_s;
    }
    void aSignInThatFailsSaysWhy()
    {
        QFETCH(QString, error);
        GitHubNotifications widget;
        m_polls = {{{u"error"_s, error}}};
        widget.signIn();
        QTRY_VERIFY(!widget.authBusy());
        QTEST(widget.error(), "shown");
        QVERIFY(widget.needsSignIn());
    }

public Q_SLOTS:
    void open(const QUrl &url) { m_opened.append(url); }

private:
    HttpResponse answer(const HttpRequest &request)
    {
        const QString path = request.path();
        if (const auto found = m_answers.constFind(path); found != m_answers.cend())
            return *found;
        if (path == u"/login/device/code")
            return HttpResponse::json({{u"device_code"_s, u"device"_s},
                                       {u"user_code"_s, u"TEST-CODE"_s},
                                       {u"verification_uri"_s, u"https://github.com/login/device"_s},
                                       {u"interval"_s, 5}});
        if (path == u"/login/oauth/access_token")
            return HttpResponse::json(m_polls.takeFirst());
        if (m_status != 200)
            return {m_status, "{}"};
        if (request.method != u"GET" && request.method != u"POST")
            return {205, {}};
        if (path == u"/notifications")
            return {200, QJsonDocument(m_list).toJson()};
        if (!isProfile(request))
            return HttpResponse::json({{u"data"_s, m_states}});
        if (m_viewer.isEmpty())
            return HttpResponse::json({{u"errors"_s, QJsonArray{QJsonObject{{u"message"_s, u"Down"_s}}}}});
        return HttpResponse::json({{u"data"_s, QJsonObject{{u"viewer"_s, m_viewer}}}});
    }

    static bool isProfile(const HttpRequest &request)
    {
        return request.json()[u"query"_s].toString().contains(u"viewer"_s);
    }
    // Whether data was loaded and no request is running
    bool isDone(const GitHubNotifications &widget) const
    {
        return !tokens().isEmpty() && !widget.loading() && !widget.needsSignIn();
    }
    // The tokens used to request the first page
    QStringList tokens() const
    {
        QStringList tokens;
        for (const HttpRequest &request : m_server->requests) {
            if (request.method == u"GET" && request.path() == u"/notifications")
                tokens.append(QString::fromUtf8(request.headers["authorization"]).remove(u"Bearer "_s));
        }
        return tokens;
    }
    QStringList sent(const QString &method) const
    {
        QStringList paths;
        for (const HttpRequest &request : m_server->requests) {
            if (request.method == method)
                paths.append(request.path());
        }
        return paths;
    }
    int profileRequests() const { return int(std::ranges::count_if(m_server->requests, isProfile)); }

    std::optional<testkit::Home> m_home;
    std::optional<testkit::FakeHttp> m_server;
    QJsonArray m_list;
    QJsonObject m_states;
    QJsonObject m_viewer;
    int m_status = 200;
    // Responses that replace the default ones, by path
    QHash<QString, HttpResponse> m_answers;
    QList<QJsonObject> m_polls;
    QList<QUrl> m_opened;
};

Q_DECLARE_METATYPE(GitHubNotification)

YASB_TEST(TestGitHub)
#include "tst_github.moc"
