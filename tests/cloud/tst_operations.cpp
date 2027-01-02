#include "cloud/operations.h"
#include "cloud/cloud_settings.h"
#include "cloud/encryption.h"
#include "core/files.h"
#include "core/version.h"
#include "core/zip_file.h"
#include "fake_cloud.h"

#include <QLockFile>
#include <QTcpServer>

using testkit::entriesIn;
using testkit::failureOf;
using testkit::FakeCloud;

namespace {

const QMap<QString, QByteArray> CONFIG{{u".env"_s, "KEY=1"},
                                       {u"config.yaml"_s, "bars: {}"},
                                       {u"themes/größe 日本.qml"_s, "import QtQuick"},
                                       {u"yasb.log"_s, "a line"}};

QMap<QString, QByteArray> configNow()
{
    QMap<QString, QByteArray> files;
    for (const QString &name : files::in(paths::configDir()))
        files.insert(name, testkit::read(paths::configDir() + u'/' + name));
    return files;
}

// A PC with a config and a signed-in user
struct Pc
{
    const testkit::Home home;
    FakeCloud server;
    cloud::Session session{server.outside().server};
    cloud::Api api{session};
    QStringList steps;

    Pc()
    {
        for (auto file = CONFIG.begin(); file != CONFIG.end(); ++file)
            home.config(file.key(), file.value());
        FakeCloud::signIn();
        session.load();
    }

    cloud::Status status()
    {
        return [this](const QString &step) { steps.append(step); };
    }
    QString backUp(const QString &note = {}, qint64 most = cloud::UNLIMITED)
    {
        return cloud::backUp(api, note, most, status());
    }
    cloud::Restored restore(const QString &id) { return cloud::restore(api, id, server.bar.process(), status()); }
    // Adds a backup that wasn't created by YASB or was changed on the server
    void add(const QString &id, const QByteArray &archive)
    {
        const QString plain = home.path(u"plain"_s), encrypted = home.path(u"encrypted"_s);
        files::write(plain, archive);
        cloud::encryptFile(plain, encrypted, session.credentials().masterKey);
        server.add(id, id, files::read(encrypted));
    }
};

} // namespace

class TestOperations : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void signingInAndOut()
    {
        const testkit::Home home;
        QVERIFY(!cloud::Session().load());
        cloud::Session session;
        QJsonObject answer = FakeCloud::signInAnswer();
        for (const QString &name : {u"access_token"_s, u"master_key"_s}) {
            QJsonObject incomplete = answer;
            incomplete.remove(name);
            QVERIFY(!session.signIn(incomplete));
        }
        answer[u"master_key"_s] = u"c2hvcnQ="_s;
        QVERIFY(!session.signIn(answer));
        QVERIFY(!cloud::Session().load());
        QVERIFY(session.signIn(FakeCloud::signInAnswer()));

        cloud::Session again;
        QVERIFY(again.load());
        QCOMPARE(again.credentials().accessToken, u"token"_s);
        QCOMPARE(again.credentials().email, u"e@example.com"_s);
        QCOMPARE(again.credentials().masterKey, QByteArray(32, 'k'));
        QVERIFY(!testkit::read(cloud::dataPath(u"session.bin"_s)).contains("token"));

        // The server has rejected an old token, so the current one is kept
        again.refused(u"older"_s);
        QVERIFY(cloud::Session().load());
        {
            // The scheduled task may have the file open
            const HANDLE open = CreateFileW(win::wide(cloud::dataPath(u"session.bin"_s)), GENERIC_READ,
                                            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            QCOMPARE_NE(open, INVALID_HANDLE_VALUE);
            again.signOut();
            CloseHandle(open);
        }
        QVERIFY(!cloud::Session().load());
        QVERIFY(!QFile::exists(cloud::dataPath(u"vault.bin"_s)));
    }

    void tokensWithoutTheKey()
    {
        const testkit::Home home;
        FakeCloud::signIn();
        QVERIFY(QFile::remove(cloud::dataPath(u"vault.bin"_s)));
        QVERIFY(!cloud::Session().load());
        QVERIFY(!QFile::exists(cloud::dataPath(u"session.bin"_s)));
    }

    void whatTheServerIsTold()
    {
        Pc pc;
        QList<testkit::HttpRequest> requests;
        pc.server.before = [&](const testkit::HttpRequest &request) {
            requests.append(request);
            return std::nullopt;
        };
        const QString id = pc.backUp(u"  before the update  "_s);
        QCOMPARE(pc.server.takeRequests(), (QStringList{u"POST /backups"_s, u"PUT /backups/%1/content"_s.arg(id)}));
        for (const auto &request : requests)
            QCOMPARE(request.headers.value("authorization"), "Bearer token");
        QVERIFY(requests[0].headers.value("user-agent").startsWith("YASB-Cloud/"));
        QCOMPARE(requests[0].headers.value("content-type"), "application/json");
        QCOMPARE(requests[1].headers.value("content-type"), "application/octet-stream");
        const QJsonObject data = requests[0].json();
        QCOMPARE(data[u"note"_s].toString(), u"before the update"_s);
        QCOMPARE(data[u"file_count"_s].toInt(), 3);
        QCOMPARE(data[u"device_name"_s].toString(), cloud::deviceName());
        QCOMPARE(data[u"app_version"_s].toString(), QLatin1StringView(yasb::VERSION));
        QCOMPARE(pc.steps, (QStringList{u"Backing up..."_s, u"Uploading..."_s}));
        QVERIFY(!pc.server.backups[0].content.contains("config.yaml"));

        QCOMPARE(pc.server.backups.size(), 1);
        pc.backUp();
        QCOMPARE(pc.server.backups[0].data[u"note"_s].toString(), cloud::deviceName());
        pc.backUp(QString(200, u'n'));
        QCOMPARE(pc.server.backups[0].data[u"note"_s].toString().size(), 100);
    }

    void backUpAndRestore()
    {
        Pc pc;
        cloud::Settings{.exclude = {u"*.env"_s}}.save();
        const QString id = pc.backUp();
        cloud::Settings().save();
        QCOMPARE(entriesIn(cloud::dataPath()),
                 (QStringList{u"autobackup.json"_s, u"session.bin"_s, u"settings.json"_s, u"vault.bin"_s}));

        pc.home.config(u"config.yaml"_s, "changed");
        pc.home.config(u"widgets/Later.qml"_s, "later");
        pc.home.config(u".git/HEAD"_s, "ref");
        const auto before = configNow();
        pc.server.bar.running = true;
        pc.steps.clear();
        const cloud::Restored restored = pc.restore(id);

        QCOMPARE(restored.files, 2);
        QVERIFY(restored.barRuns);
        QCOMPARE(pc.server.bar.calls, (QStringList{u"stop"_s, u"start"_s}));
        QCOMPARE(pc.steps, (QStringList{u"Downloading..."_s, u"Restoring..."_s}));
        auto expected = CONFIG;
        expected.remove(u".env"_s);
        expected.remove(u"yasb.log"_s);
        expected[u".git/HEAD"_s] = "ref";
        QCOMPARE(configNow(), expected);
        // The backup of the replaced files also contains the ones that a normal backup excludes
        const QString safety = cloud::dataPath(u"safety"_s);
        QCOMPARE(entriesIn(safety).size(), 1);
        auto saved = zip::read(testkit::read(safety + u'/' + entriesIn(safety)[0]));
        saved[u".git/HEAD"_s] = "ref";
        QCOMPARE(saved, before);
        QCOMPARE(entriesIn(pc.home.path({})), (QStringList{u"config"_s, u"local"_s}));
        QVERIFY(!QFile::exists(cloud::dataPath(u"tmp"_s)));
    }

    void onlyTheLastFiveCopiesAreKept()
    {
        Pc pc;
        const QString safety = cloud::dataPath(u"safety"_s);
        for (int day = 1; day < 8; ++day)
            QVERIFY(testkit::write(safety + u"/config-2026080%1-120000.zip"_s.arg(day), "old"));
        QVERIFY(testkit::write(safety + u"/mine.zip"_s, "mine"));
        pc.restore(pc.backUp());
        const QStringList left = entriesIn(safety);
        QCOMPARE(left.size(), 6);
        QCOMPARE(left[0], u"config-20260804-120000.zip"_s);
        QCOMPARE(left[5], u"mine.zip"_s);
    }

    void aBarThatWasStoppedStaysSo()
    {
        Pc pc;
        QVERIFY(pc.restore(pc.backUp()).barRuns);
        QCOMPARE(pc.server.bar.calls, QStringList());
        pc.server.bar.running = true;
        pc.server.bar.startsAgain = false;
        QVERIFY(!pc.restore(pc.server.backups[0].data[u"id"_s].toString()).barRuns);
        QCOMPARE(pc.server.bar.calls, (QStringList{u"stop"_s, u"start"_s}));
    }

    void aRestoreThatFailsChangesNothing()
    {
        Pc pc;
        const auto before = configNow();
        pc.server.bar.running = true;
        const auto unchanged = [&] {
            return configNow() == before && !QFile::exists(cloud::dataPath(u"safety"_s))
                   && !QFile::exists(cloud::dataPath(u"tmp"_s)) && pc.server.bar.running
                   && entriesIn(pc.home.path({})).filter(u".yasb-"_s).isEmpty();
        };
        const QByteArray archive = zip::make({{u"config.yaml"_s, "new"}, {u"good567.txt"_s, "x"}});
        pc.add(u"a1"_s, QByteArray(archive).replace("good567.txt", "../evil.txt"));
        QVERIFY(failureOf([&] { pc.restore(u"a1"_s); }).contains(u"isn't allowed"_s));
        QVERIFY(unchanged());
        pc.add(u"a2"_s, "not a zip");
        QVERIFY(!failureOf([&] { pc.restore(u"a2"_s); }).isEmpty());
        QVERIFY(unchanged());
        pc.server.add(u"a3"_s, {}, "not encrypted at all");
        QVERIFY(!failureOf([&] { pc.restore(u"a3"_s); }).isEmpty());
        QVERIFY(unchanged());
        QCOMPARE(failureOf([&] { pc.restore(u"b1"_s); }), u"There is no such backup"_s);
        QVERIFY(unchanged());
        QCOMPARE(pc.server.bar.calls, QStringList());

        // This is only checked after the bar was stopped, because the bar itself could be using the file
        pc.add(u"a4"_s, archive);
        QFile open(paths::configFile());
        QVERIFY(open.open(QIODevice::ReadOnly));
        QVERIFY(failureOf([&] { pc.restore(u"a4"_s); }).contains(u"config.yaml is in use"_s));
        open.close();
        QVERIFY(unchanged());
        QCOMPARE(pc.server.bar.calls, (QStringList{u"stop"_s, u"start"_s}));
    }

    // Names that aren't allowed in Windows or point to another folder
    void hostileNames_data()
    {
        QTest::addColumn<QString>("name");
        for (const QString &name : {u"../escape.yaml"_s,
                                    u"a/../../escape.yaml"_s,
                                    u"/absolute.yaml"_s,
                                    u"//server/share/x.yaml"_s,
                                    u"C:/windows/system32/evil.dll"_s,
                                    u"C:evil.dll"_s,
                                    u"..\\escape.yaml"_s,
                                    u"a\\..\\..\\escape.yaml"_s,
                                    u"notes.txt:hidden"_s,
                                    u"CON"_s,
                                    u"CON.txt"_s,
                                    u"aux.yaml"_s,
                                    u"COM1"_s,
                                    u"LPT9.qml"_s,
                                    u"nul"_s,
                                    u"sub/PRN.txt"_s,
                                    u"CONOUT$"_s,
                                    u"trailing. /x.yaml"_s,
                                    u"trailing./x.yaml"_s,
                                    u"with\1control.yaml"_s,
                                    u"a/.."_s,
                                    u"./a"_s,
                                    u"a//b.yaml"_s})
            QTest::addRow("%s", qPrintable(name)) << name;
    }

    void hostileNames()
    {
        QFETCH(const QString, name);
        const QTemporaryDir folder;
        // Some programs that create ZIP files allow such names
        const QByteArray path = name.toUtf8(), other(path.size(), 'q');
        const QByteArray archive = zip::make({{u"config.yaml"_s, "fine"}, {QString::fromLatin1(other), "evil"}});
        files::write(folder.filePath(u"a.zip"_s), QByteArray(archive).replace(other, path));
        const QString failure = failureOf([&] { zip::unpack(folder.filePath(u"a.zip"_s), folder.filePath(u"out"_s)); });
        QVERIFY2(!failure.isEmpty(), qPrintable(name));
        QCOMPARE(entriesIn(folder.path()), QStringList{u"a.zip"_s});
    }

    void aCopyLeavesTheFolderAsItIs()
    {
        Pc pc;
        const auto before = configNow();
        pc.backUp();
        const QString documents = pc.home.path(u"documents"_s);
        QVERIFY(testkit::write(documents + u"/tax.pdf"_s, "mine"));
        pc.server.backups[0].data[u"created_at"_s] = u"2026-08-01T10:20:30.5Z"_s;
        const cloud::Backup backup = pc.api.backup(pc.server.backups[0].data[u"id"_s].toString());
        const QString folder = cloud::saveCopy(pc.api, backup, documents, pc.status());
        QCOMPARE(folder, QDir::toNativeSeparators(documents + u"/yasb-backup-2026-08-01-10-20-30"_s));
        QCOMPARE(files::in(folder), (QStringList{u".env"_s, u"config.yaml"_s, u"themes/größe 日本.qml"_s}));
        QCOMPARE(entriesIn(documents), (QStringList{u"tax.pdf"_s, u"yasb-backup-2026-08-01-10-20-30"_s}));
        QCOMPARE(configNow(), before);
        QCOMPARE(pc.server.bar.calls, QStringList());
    }

    void onlyOneAtATime()
    {
        Pc pc;
        const QString busy = u"Something else is still running. Wait for it to finish and try again."_s;
        const QString id = pc.backUp();
        pc.server.takeRequests();
        QVERIFY(testkit::write(cloud::dataPath(u"tmp/of-the-other"_s), "x"));
        {
            QLockFile other(cloud::dataPath(u"cloud.lock"_s));
            QVERIFY(other.tryLock());
            QCOMPARE(failureOf([&] { pc.backUp(); }), busy);
            QCOMPARE(failureOf([&] { pc.restore(id); }), busy);
            QVERIFY(QFile::exists(cloud::dataPath(u"tmp/of-the-other"_s)));
        }
        QCOMPARE(pc.server.takeRequests(), QStringList());
        // When the lock is free, the folder was left by a program that was killed, and it is removed
        pc.backUp();
        QVERIFY(!QFile::exists(cloud::dataPath(u"tmp"_s)));
    }

    void morePlanThanAllowed()
    {
        Pc pc;
        QCOMPARE(failureOf([&] { pc.backUp({}, 10); }), u"This backup is 27 B, your plan allows 10 B."_s);
        QCOMPARE(pc.server.takeRequests(), QStringList());
    }

    void stoppingLeavesNothingBehind()
    {
        Pc pc;
        std::stop_source stop;
        cloud::Api api(pc.session, stop.get_token());
        // During the request
        pc.server.before = [&](const testkit::HttpRequest &request) -> std::optional<testkit::HttpResponse> {
            if (request.method != u"PUT"_s)
                return std::nullopt;
            std::thread([&] { stop.request_stop(); }).join();
            return testkit::HttpResponse{0};
        };
        QElapsedTimer timer;
        timer.start();
        QVERIFY_THROWS_EXCEPTION(background::Cancelled, cloud::backUp(api, {}, cloud::UNLIMITED, pc.status()));
        // It doesn't wait for the response
        QVERIFY(timer.durationElapsed() < pc.server.patience);
        QCOMPARE(entriesIn(cloud::dataPath()), (QStringList{u"session.bin"_s, u"vault.bin"_s}));
    }

    void whatWentWrong()
    {
        Pc pc;
        std::optional<testkit::HttpResponse> response;
        pc.server.before = [&](const testkit::HttpRequest &) { return response; };
        const auto errorOf = [&] {
            try {
                pc.api.account();
            } catch (const cloud::ApiError &error) {
                return u"%1 %2 %3"_s.arg(error.status).arg(error.code, error.text);
            }
            return QString();
        };
        QCOMPARE(errorOf(), QString());
        response = {500, "<html>"};
        QCOMPARE(errorOf(), u"500 server_error Unexpected server response (500)"_s);
        response = FakeCloud::error(409, u"quota"_s, u"Your storage is full"_s);
        QCOMPARE(errorOf(), u"409 quota Your storage is full"_s);
        // Don't follow a redirect to another server, because it would receive the token
        response = {302, {}, {"Location: http://localhost:1/v1/me"}};
        QVERIFY(!errorOf().isEmpty());
        // The response has an unexpected format
        response = {200, "[1, 2]"};
        QCOMPARE(errorOf(), QString());
        // The user stays signed in after all of these errors
        QVERIFY(cloud::Session().load());

        response = {};
        pc.server.tokens.clear();
        QCOMPARE(errorOf(), u"401 unauthenticated Session has expired"_s);
        QVERIFY(!cloud::Session().load());

        // The server never responds
        response = {0};
        pc.server.patience = std::chrono::milliseconds(200);
        FakeCloud::signIn();
        cloud::Session impatient(pc.server.outside().server);
        impatient.load();
        QCOMPARE(failureOf([&] { cloud::Api(impatient).account(); }), u"The server did not respond in time"_s);

        QTcpServer unused;
        unused.listen(QHostAddress::LocalHost);
        const quint16 port = unused.serverPort();
        unused.close();
        cloud::Session session({u"http://127.0.0.1:%1"_s.arg(port), std::chrono::seconds(5)});
        QCOMPARE(failureOf([&] { cloud::Api(session).account(); }),
                 u"Could not reach YASB Cloud. Check your connection."_s);
    }

    void aDownloadThatFailsIsNoBackup()
    {
        Pc pc;
        const QString id = pc.backUp();
        pc.server.before = [](const testkit::HttpRequest &) {
            return FakeCloud::error(410, u"gone"_s, u"It is gone"_s);
        };
        const QString file = pc.home.path(u"a.ysb"_s);
        QCOMPARE(failureOf([&] { pc.api.download(id, file); }), u"It is gone"_s);
        QCOMPARE(testkit::read(file), QByteArray());
    }
};

YASB_TEST(TestOperations)
#include "tst_operations.moc"
