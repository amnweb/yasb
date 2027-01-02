#include "cloud/auto_backup.h"
#include "cloud/cloud_settings.h"
#include "cloud/operations.h"
#include "core/json_file.h"
#include "fake_cloud.h"

#include <thread>

using testkit::FakeCloud;

namespace {

struct Pc
{
    const testkit::Home home;
    FakeCloud server;

    Pc()
    {
        home.config(u"config.yaml"_s, "one");
        cloud::Settings{.exclude = {u"*.env"_s}, .autoBackup = true}.save();
        FakeCloud::signIn();
    }

    // Returns the exit code, and "backup" for every backup that was created
    QString check()
    {
        const qsizetype before = server.backups.size();
        int code = -1;
        // Use a separate thread, because the schedule calls this one
        QEventLoop loop;
        std::thread task([&] {
            code = cloud::autoBackup(server.outside());
            background::post([&] { loop.quit(); });
        });
        loop.exec();
        task.join();
        return QString::number(code) + (server.backups.size() > before ? u" backup"_s : QString());
    }
};

} // namespace

class TestAutoBackup : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void onceTheConfigStaysTheSame()
    {
        Pc pc;
        for (int edit = 0; edit < 3; ++edit) {
            pc.home.config(u"themes/a.qml"_s, QByteArray(edit + 1, 'x'));
            QCOMPARE(pc.check(), u"0"_s);
        }
        QCOMPARE(pc.check(), u"0 backup"_s);
        QCOMPARE(pc.server.backups[0].data[u"note"_s].toString(), cloud::deviceName() + u" (auto)"_s);
        pc.server.takeRequests();
        QCOMPARE(pc.check(), u"0"_s);
        QCOMPARE(pc.check(), u"0"_s);

        // Changes in excluded files don't start a backup
        pc.home.config(u"yasb.log"_s, "a line");
        pc.home.config(u"mine.env"_s, "KEY=1");
        QCOMPARE(pc.check(), u"0"_s);
        QCOMPARE(pc.server.takeRequests(), QStringList());

        QVERIFY(QFile::remove(paths::configDir() + u"/themes/a.qml"_s));
        QCOMPARE(pc.check(), u"0"_s);
        QCOMPARE(pc.check(), u"0 backup"_s);
        QCOMPARE(pc.server.scheduled, QList<bool>());
    }

    void notAfterABackupOrRestoreByHand()
    {
        Pc pc;
        cloud::Session session(pc.server.outside().server);
        QVERIFY(session.load());
        cloud::Api api(session);
        const QString id = cloud::backUp(api, {}, cloud::UNLIMITED, [](const QString &) {});
        QCOMPARE(pc.check(), u"0"_s);
        pc.home.config(u"config.yaml"_s, "something else");
        cloud::restore(api, id, pc.server.bar.process(), [](const QString &) {});
        QCOMPARE(pc.check(), u"0"_s);
        QCOMPARE(pc.check(), u"0"_s);
    }

    void aFailureIsTriedAgain()
    {
        Pc pc;
        QCOMPARE(pc.check(), u"0"_s);
        pc.server.before = [](const testkit::HttpRequest &) { return testkit::HttpResponse{503}; };
        QCOMPARE(pc.check(), u"1"_s);
        // A server error doesn't disable automatic backups
        QVERIFY(cloud::Settings::load().autoBackup);
        QCOMPARE(pc.server.scheduled, QList<bool>());
        pc.server.before = {};
        QCOMPARE(pc.check(), u"0 backup"_s);
    }

    void withoutASubscription()
    {
        Pc pc;
        QCOMPARE(pc.check(), u"0"_s);
        pc.server.account[u"access"_s] = QJsonObject{{u"can_read"_s, true}};
        QCOMPARE(pc.check(), u"0"_s);
        QVERIFY(!cloud::Settings::load().autoBackup);
        QCOMPARE(cloud::Settings::load().exclude, QStringList{u"*.env"_s});
        QCOMPARE(pc.server.scheduled, QList{false});
        QCOMPARE(pc.server.toasts.size(), 1);
        QCOMPARE(pc.server.toasts[0].title, u"Automatic backup turned off"_s);
        QCOMPARE(pc.server.toasts[0].link, QUrl(u"https://cloud.yasb.dev/account"_s));

        // If the task still exists although the setting is off, it deletes itself without reading the config
        QVERIFY(QFile::remove(cloud::dataPath(u"autobackup.json"_s)));
        QCOMPARE(pc.check(), u"0"_s);
        QCOMPARE(pc.server.scheduled, (QList{false, false}));
        QVERIFY(!QFile::exists(cloud::dataPath(u"autobackup.json"_s)));
    }

    void signedOut()
    {
        Pc pc;
        cloud::Session().signOut();
        QCOMPARE(pc.check(), u"0"_s);
        QCOMPARE(pc.check(), u"0"_s);
        QVERIFY(cloud::Settings::load().autoBackup);
        // Backups continue when the user has signed in again
        FakeCloud::signIn();
        QCOMPARE(pc.check(), u"0 backup"_s);
    }

    // The window and the task can save at the same time. One of them may fail, but the file is always complete.
    void twoWriteTheSettings()
    {
        const testkit::Home home;
        QStringList rules;
        for (int rule = 0; rule < 100; ++rule)
            rules.append(u"rule-%1/*.conf"_s.arg(rule));
        const auto write = [&](bool on) {
            for (int time = 0; time < 60; ++time)
                cloud::Settings{.exclude = rules, .autoBackup = on}.save();
        };
        std::thread other(write, true);
        write(false);
        other.join();
        QCOMPARE(cloud::Settings::load().exclude, rules);
        QCOMPARE(testkit::entriesIn(cloud::dataPath()), QStringList{u"settings.json"_s});
    }

    void settingsThatTheUserEdited()
    {
        const testkit::Home home;
        const QString file = cloud::dataPath(u"settings.json"_s);
        QVERIFY(testkit::write(file, R"({"exclude": [" a ", "a", "", 5, null, "b"], "auto_backup": true})"));
        QCOMPARE(cloud::Settings::load().exclude, (QStringList{u"a"_s, u"b"_s}));
        QVERIFY(!cloud::Settings::load().autoBackup);
        QVERIFY(testkit::write(file, "{"));
        testkit::expectLog(QtWarningMsg, u"settings.json"_s);
        QCOMPARE(cloud::Settings::load().exclude, QStringList());
    }
};

YASB_TEST(TestAutoBackup)
#include "tst_auto_backup.moc"
