#include "cloud/cloud.h"
#include "fake_cloud.h"

#include <QClipboard>
#include <QWindow>

#include <future>

using namespace std::chrono_literals;
using testkit::FakeCloud;

namespace {

// The window of yasb_cloud.exe, off screen and with a fake server
struct Shown
{
    const testkit::Home home;
    FakeCloud server;
    std::unique_ptr<Cloud> cloud;
    std::unique_ptr<QObject> window;

    ~Shown()
    {
        if (cloud) {
            cloud->shutdown();
            // Running work may need this thread, where the server runs as well
            const auto ended = std::async(std::launch::async, [this] { cloud->wait(); });
            QTRY_COMPARE(ended.wait_for(0s), std::future_status::ready);
        }
        window.reset();
    }

    void start()
    {
        cloud = std::make_unique<Cloud>(server.outside());
        cloud->start();
    }

    // Returns null if it can't be loaded
    QObject *open(QQmlEngine *engine)
    {
        QQmlComponent component(engine);
        component.loadFromModule("Yasb.Cloud", "CloudWindow");
        window.reset(component.createWithInitialProperties({{u"cloud"_s, QVariant::fromValue(cloud.get())}}));
        if (!window)
            qWarning().noquote() << component.errorString();
        return window.get();
    }

    QStringList column(const char *role) const
    {
        const auto *list = qobject_cast<QAbstractItemModel *>(cloud->backups());
        QStringList values;
        for (int row = 0; row < list->rowCount(); ++row)
            values.append(list->data(list->index(row, 0), list->roleNames().key(role)).toString());
        return values;
    }
};

cloud::Account accountWith(const QJsonObject &access, const QJsonObject &limits = {}, const QJsonObject &usage = {},
                           const QJsonObject &more = {})
{
    QJsonObject subscription{
        {u"plan_id"_s, u"starter"_s}, {u"status"_s, u"active"_s}, {u"current_period_end"_s, u"2027-01-12T12:00:00Z"_s}};
    for (auto value = more.begin(); value != more.end(); ++value)
        subscription[value.key()] = value.value();
    return cloud::Account::fromJson(
        {{u"subscription"_s, subscription}, {u"access"_s, access}, {u"limits"_s, limits}, {u"usage"_s, usage}});
}

const QJsonObject ALL{{u"can_read"_s, true}, {u"can_write"_s, true}};
constexpr int MB = 1024 * 1024;

} // namespace

class TestCloudWindow : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase() { m_engine = new QQmlEngine(this); }

    void whatIsWrongWithASubscription()
    {
        const auto plan = [](bool read, bool write, const QString &reason) {
            return accountWith({{u"can_read"_s, read}, {u"can_write"_s, write}, {u"reason"_s, reason}}).planText();
        };
        // The server uses the same reason for three states
        QCOMPARE(plan(true, true, u"payment_past_due"_s), u"Payment failed"_s);
        QCOMPARE(plan(true, false, u"payment_past_due"_s), u"Subscription ended"_s);
        QCOMPARE(plan(false, false, u"payment_past_due"_s), u"Subscription expired"_s);
        QCOMPARE(plan(false, false, u"subscription_expired"_s), u"Subscription expired"_s);
        QCOMPARE(plan(false, false, u"no_subscription"_s), u"No active subscription"_s);

        const cloud::Account ended = accountWith({{u"can_read"_s, true}, {u"read_until"_s, u"2027-01-08T12:00:00Z"_s}});
        QCOMPARE(ended.problem(), u"Subscription ended · Backups deleted 08 Jan"_s);
        QCOMPARE(ended.state(), u"critical"_s);
    }

    void storage()
    {
        const auto using_ = [](qint64 bytes, qint64 most, const QJsonObject &more = {}) {
            return accountWith(ALL, {{u"max_storage_bytes"_s, most}, {u"max_snapshots"_s, 50}},
                               {{u"bytes"_s, bytes}, {u"snapshots"_s, 12}}, more);
        };
        QCOMPARE(using_(5, 20).storageUsed(), 0.25);
        QCOMPARE(using_(30, 20).storageUsed(), 1.0);
        QCOMPARE(using_(5, 0).storageUsed(), -1.0);
        QCOMPARE(using_(17 * MB, 20 * MB).problem(), u"Storage almost full · 17.0 MB of 20.0 MB"_s);
        QCOMPARE(using_(17 * MB, 20 * MB).state(), u"caution"_s);
        QCOMPARE(using_(15 * MB, 20 * MB).problem(), QString());
        QCOMPARE(using_(15 * MB, 20 * MB).state(), u"normal"_s);
        QCOMPARE(using_(MB / 2, 20 * MB).planText(), u"Starter · Active until 12 Jan 2027"_s);
        QCOMPARE(using_(MB / 2, 20 * MB).usageText(), u"512.0 KB of 20.0 MB · 12 of 50 backups"_s);
        QCOMPARE(using_(1, 1, {{u"cancel_at_period_end"_s, true}}).planText(), u"Starter · Ends 12 Jan 2027"_s);
        QCOMPARE(accountWith(ALL, {{u"max_storage_bytes"_s, 20 * MB}, {u"max_snapshots"_s, -1}},
                             {{u"bytes"_s, 1}, {u"snapshots"_s, 1}})
                     .usageText(),
                 u"1 B of 20.0 MB · 1 backup"_s);
    }

    void howLongAgo()
    {
        const auto ago = [](int seconds) {
            cloud::Backup backup{.device = u"PC"_s, .version = u"3.0.0"_s, .size = 1536};
            backup.created = QDateTime::currentDateTimeUtc().addSecs(-seconds).toString(Qt::ISODate);
            return backup.details().section(u"  ·  "_s, 0, 0);
        };
        QCOMPARE(ago(10), u"Just now"_s);
        QCOMPARE(ago(300), u"5 min ago"_s);
        QCOMPARE(ago(3700), u"1 hour ago"_s);
        QCOMPARE(ago(3 * 86400 + 5), u"3 days ago"_s);
        const cloud::Backup old{.created = u"2026-01-05T12:00:00Z"_s, .size = 1536};
        QVERIFY(old.details().startsWith(u"05 Jan 2026, "_s));
        QVERIFY(old.details().endsWith(u"  ·  1.5 KB  ·  Unknown PC  ·  vUnknown"_s));
    }

    void signingIn()
    {
        Shown shown;
        shown.server.polls = 2;
        shown.server.add(u"b1"_s, u"first"_s);
        shown.start();
        QCOMPARE(shown.cloud->page(), u"connect"_s);
        shown.cloud->signIn();
        QCOMPARE(shown.cloud->signInState(), u"connecting"_s);
        QTRY_COMPARE(shown.cloud->signInState(), u"waiting"_s);
        QCOMPARE(shown.cloud->userCode(), u"ABCD-1234"_s);
        QCOMPARE(shown.server.opened, QStringList{u"https://cloud.yasb.dev/device?code=ABCD"_s});
        QTRY_COMPARE(shown.cloud->page(), u"backups"_s);
        QTRY_COMPARE(shown.column("note"), QStringList{u"first"_s});
        QCOMPARE(shown.cloud->accountEmail(), u"e@example.com"_s);
        QVERIFY(cloud::Session().load());

        shown.cloud->signOut();
        QCOMPARE(shown.cloud->page(), u"connect"_s);
        QCOMPARE(shown.column("note"), QStringList());
        QVERIFY(!cloud::Session().load());
        QTRY_VERIFY(shown.server.tokens.isEmpty());
    }

    void aSignInThatFails()
    {
        Shown shown;
        shown.start();
        QSignalSpy messages(shown.cloud.get(), &Cloud::messageRequested);
        const auto expect = [&](const QString &title, const QString &message) {
            shown.cloud->signIn();
            QTRY_COMPARE(messages.size(), 1);
            QCOMPARE(messages.takeFirst(), (QVariantList{title, message}));
            QCOMPARE(shown.cloud->signInState(), u"idle"_s);
        };
        const auto pollGives = [&](int status, const QString &code) {
            shown.server.before = [=](const testkit::HttpRequest &request) -> std::optional<testkit::HttpResponse> {
                if (request.path() != u"/v1/device/token"_s)
                    return std::nullopt;
                return FakeCloud::error(status, code);
            };
        };
        pollGives(400, u"expired_token"_s);
        expect(u"Request Expired"_s, u"This sign-in request expired. Start again when you are ready."_s);
        pollGives(403, u"access_denied"_s);
        expect(u"Could Not Sign In"_s, u"The request was denied in the browser."_s);
        shown.server.opened.clear();
        // Windows would run this file
        shown.server.before = [](const testkit::HttpRequest &) {
            return testkit::HttpResponse::json(
                {{u"device_code"_s, u"d"_s}, {u"verification_uri_complete"_s, u"C:/Windows/System32/calc.exe"_s}});
        };
        expect(u"Could Not Sign In"_s, u"Sign-in did not complete. Please try again."_s);
        QCOMPARE(shown.server.opened, QStringList());

        shown.server.before = {};
        shown.server.polls = 1000;
        shown.cloud->signIn();
        QTRY_COMPARE(shown.cloud->signInState(), u"waiting"_s);
        shown.cloud->cancelSignIn();
        QCOMPARE(shown.cloud->signInState(), u"idle"_s);
        // The code expires before it is approved
        shown.server.polls = 0;
        QTest::qWait(100);
        QVERIFY(!cloud::Session().load());
        QCOMPARE(messages.size(), 0);
    }

    void theSessionEndedOnTheWebsite()
    {
        Shown shown;
        signedIn(shown);
        shown.server.tokens.clear();
        shown.cloud->share(u"b1"_s);
        QTRY_COMPARE(shown.cloud->page(), u"connect"_s);
        QVERIFY(!cloud::Session().load());
    }

    void withoutAConnectionTheUserStaysSignedIn()
    {
        Shown shown;
        FakeCloud::signIn();
        shown.server.before = [](const testkit::HttpRequest &) { return testkit::HttpResponse{500}; };
        shown.start();
        QSignalSpy messages(shown.cloud.get(), &Cloud::messageRequested);
        QTRY_COMPARE(messages.size(), 1);
        QCOMPARE(messages[0][0], u"Could Not Connect"_s);
        QCOMPARE(shown.cloud->page(), u"connect"_s);
        shown.server.before = {};
        shown.cloud->signIn();
        QTRY_COMPARE(shown.cloud->page(), u"backups"_s);
        QCOMPARE(shown.server.opened, QStringList());
    }

    void pagesAndSearches()
    {
        Shown shown;
        shown.server.pageSize = 2;
        for (int number = 1; number < 6; ++number)
            shown.server.add(u"a%1"_s.arg(number), number % 2 ? u"odd %1"_s.arg(number) : u"even %1"_s.arg(number));
        signedIn(shown);
        QTRY_COMPARE(shown.column("snapshotId"), (QStringList{u"b1"_s, u"a5"_s}));
        shown.server.takeRequests();
        shown.cloud->loadMore();
        shown.cloud->loadMore();
        QTRY_COMPARE(shown.column("snapshotId").size(), 4);
        QCOMPARE(shown.server.takeRequests(), QStringList{u"GET /backups?offset=2"_s});

        shown.cloud->search(u" odd "_s);
        shown.cloud->search(u"odd"_s);
        QTRY_COMPARE(shown.column("snapshotId"), (QStringList{u"a5"_s, u"a3"_s}));
        QCOMPARE(shown.server.takeRequests(), QStringList{u"GET /backups?offset=0&search=odd"_s});
        shown.cloud->loadMore();
        QTRY_COMPARE(shown.column("snapshotId"), (QStringList{u"a5"_s, u"a3"_s, u"a1"_s}));
        shown.cloud->loadMore();
        QCOMPARE(shown.server.takeRequests(), QStringList{u"GET /backups?offset=2&search=odd"_s});

        // Only the last search counts, no matter which response arrives first
        shown.cloud->search(u"even"_s);
        shown.cloud->search(u"nothing & like this"_s);
        QTRY_COMPARE(shown.column("snapshotId"), QStringList());
        QCOMPARE(shown.cloud->emptyMessage(), u"No backup matches."_s);
        QTest::qWait(50);
        QCOMPARE(shown.column("snapshotId"), QStringList());
        shown.cloud->search({});
        QTRY_COMPARE(shown.column("snapshotId").size(), 2);
    }

    void aBackupAndWhatCanBeDoneWithIt()
    {
        // Must be declared before the window, which still writes to it while closing
        QStringList steps;
        Shown shown;
        shown.home.config(u"config.yaml"_s, "bars: {}");
        signedIn(shown);
        shown.server.bar.running = true;
        QSignalSpy messages(shown.cloud.get(), &Cloud::messageRequested);
        connect(shown.cloud.get(), &Cloud::busyChanged, this, [&] { steps.append(shown.cloud->busyText()); });

        shown.cloud->backup(u"mine"_s);
        QVERIFY(shown.cloud->busy());
        shown.cloud->restore(u"b1"_s);
        QCOMPARE(messages.takeFirst()[1], u"Something else is still running. Wait for it to finish and try again."_s);
        QTRY_COMPARE(shown.column("note"), (QStringList{u"mine"_s, u"first"_s}));
        QVERIFY(!shown.cloud->busy());
        QCOMPARE(steps, (QStringList{{}, u"Backing up..."_s, u"Uploading..."_s, {}}));
        const QString id = shown.column("snapshotId")[0];

        shown.cloud->rename(id, u" better "_s);
        QTRY_COMPARE(shown.column("note")[0], u"better"_s);
        shown.cloud->rename(id, {});
        QTRY_COMPARE(shown.column("note")[0], QSysInfo::machineHostName());

        QSignalSpy links(shown.cloud.get(), &Cloud::shareLinkReady);
        shown.cloud->share(id);
        QTRY_COMPARE(links.size(), 1);
        QCOMPARE(shown.column("shareUrl")[0], u"https://cloud.yasb.dev/s/1"_s);
        shown.cloud->unshare(id);
        QTRY_COMPARE(shown.column("shareUrl")[0], QString());

        shown.home.config(u"config.yaml"_s, "changed");
        shown.cloud->restore(id);
        QTRY_VERIFY(!shown.cloud->busy());
        QCOMPARE(testkit::read(paths::configFile()), "bars: {}");
        QCOMPARE(shown.server.bar.calls, (QStringList{u"stop"_s, u"start"_s}));

        const QString copies = shown.home.path(u"copies"_s);
        shown.cloud->saveCopy(id, QUrl::fromLocalFile(copies));
        QTRY_VERIFY(!shown.cloud->busy());
        QCOMPARE(testkit::entriesIn(copies).size(), 1);
        QCOMPARE(shown.server.opened,
                 QStringList{QDir::toNativeSeparators(copies + u'/' + testkit::entriesIn(copies)[0])});

        shown.cloud->remove(id);
        QCOMPARE(shown.column("pending"), (QStringList{u"true"_s, u"false"_s}));
        QTRY_COMPARE(shown.column("note"), QStringList{u"first"_s});
        // Another PC has already deleted it
        shown.server.backups.clear();
        shown.cloud->remove(u"b1"_s);
        QTRY_COMPARE(messages.size(), 1);
        QCOMPARE(shown.column("pending"), QStringList{u"false"_s});
    }

    void closingWhileItUploads()
    {
        bool uploads = false;
        Shown shown;
        shown.home.config(u"config.yaml"_s, "bars: {}");
        signedIn(shown);
        shown.server.before = [&](const testkit::HttpRequest &request) -> std::optional<testkit::HttpResponse> {
            if (request.method != u"PUT"_s)
                return std::nullopt;
            uploads = true;
            return testkit::HttpResponse{0};
        };
        shown.cloud->backup({});
        QTRY_VERIFY(uploads);
        QElapsedTimer timer;
        timer.start();
        shown.cloud->shutdown();
        shown.cloud->wait();
        // It doesn't wait for the response
        QVERIFY(timer.durationElapsed() < shown.server.patience);
        QVERIFY(!QFile::exists(cloud::dataPath(u"tmp"_s)));
        QVERIFY(!QFile::exists(cloud::dataPath(u"cloud.lock"_s)));
    }

    void settingsPage()
    {
        Shown shown;
        shown.home.config(u"config.yaml"_s, "bars: {}");
        shown.home.config(u"keys.env"_s, QByteArray(2048, 'x'));
        signedIn(shown);
        Cloud &cloud = *shown.cloud;
        QSignalSpy messages(&cloud, &Cloud::messageRequested);
        cloud.openSettings();
        QCOMPARE(cloud.page(), u"settings"_s);
        cloud.previewExcluded();
        QTRY_COMPARE(cloud.infoMessage(), u"Your rules do not match anything in the configuration folder."_s);
        cloud.addRule(u" *.env "_s);
        cloud.addRule(u"*.env"_s);
        cloud.addRule(u"a"_s);
        cloud.removeRule(u"a"_s);
        QCOMPARE(cloud.excludeRules(), QVariantList{u"*.env"_s});
        cloud.previewExcluded();
        QTRY_COMPARE(cloud.infoMessage(), u"1 of 2 files would be left out, saving 2.0 KB."_s);
        for (int rule = 0; rule < 99; ++rule)
            cloud.addRule(QString::number(rule));
        cloud.addRule(u"one more"_s);
        QCOMPARE(cloud.infoTitle(), u"Too many rules"_s);
        QCOMPARE(cloud::Settings::load().exclude.size(), 100);

        cloud.setAutoBackup(true);
        QVERIFY(cloud.autoBackup());
        QTRY_COMPARE(shown.server.scheduled, QList{true});
        cloud.setAutoBackup(false);
        QTRY_COMPARE(shown.server.scheduled, (QList{true, false}));
        shown.server.scheduleFailure = u"Access is denied."_s;
        cloud.setAutoBackup(true);
        QTRY_COMPARE(messages.size(), 1);
        QCOMPARE(messages[0][1], u"Automatic backup could not be scheduled. Access is denied."_s);
        QVERIFY(!cloud.autoBackup());
        QVERIFY(!cloud::Settings::load().autoBackup);
    }

    void theWindow()
    {
        Shown shown;
        testkit::failOnWarnings();
        signedIn(shown);
        QVERIFY(shown.open(m_engine));
        auto *window = qobject_cast<QWindow *>(shown.window.get());
        window->show();
        QObject *list = nullptr;
        for (QObject *child : window->findChildren<QObject *>()) {
            if (child->property("model").value<QObject *>() == shown.cloud->backups())
                list = child;
        }
        QVERIFY(list);
        QTRY_COMPARE(list->property("count"), 1);
        window->setProperty("searchText", u"nothing"_s);
        QTRY_COMPARE(list->property("count"), 0);
        shown.cloud->openSettings();
        QTest::qWait(50);
        shown.cloud->signOut();
        QCOMPARE(window->property("searchText"), QString());
        // Loads the page for signing in
        QTest::qWait(50);
    }

private:
    // Shows the backups of a user. The newest one is b1.
    static void signedIn(Shown &shown)
    {
        shown.server.add(u"b1"_s, u"first"_s);
        FakeCloud::signIn();
        shown.start();
        QCOMPARE(shown.cloud->page(), u"loading"_s);
        QTRY_COMPARE(shown.cloud->page(), u"backups"_s);
        QTRY_VERIFY(!shown.column("note").isEmpty());
    }

    QQmlEngine *m_engine = nullptr;
};

YASB_TEST(TestCloudWindow)
#include "tst_cloud_window.moc"
