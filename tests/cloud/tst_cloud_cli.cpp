#include "cli/cloud.h"
#include "cloud/operations.h"
#include "fake_cloud.h"

using testkit::FakeCloud;

namespace {

struct Pc
{
    const testkit::Home home;
    FakeCloud server;
    std::stop_source stop;
    QString answer;
    QString output;

    Pc() { home.config(u"config.yaml"_s, "bars: {}"); }

    // Returns the exit code. The printed text is in output.
    int run(const QStringList &arguments)
    {
        output.clear();
        const cli::Parsed parsed = cli::parse(cli::root(), QStringList{u"cloud"_s} + arguments);
        if (!parsed.error.isEmpty()) {
            output = parsed.error;
            return -1;
        }
        const cli::Terminal terminal{[this](const QString &text) { output += text + u'\n'; },
                                     [this](const QString &question) {
                                         output += question + answer + u'\n';
                                         return answer;
                                     }};
        return cli::runCloud(parsed, server.outside(), terminal, stop.get_token());
    }
};

const QString FIRST = u"0123456789abcdef0123456789abcdef"_s, SECOND = u"aaaaaaaaaaaa56789abcdef012345678"_s;

} // namespace

class TestCloudCli : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void signInAndOut()
    {
        Pc pc;
        QCOMPARE(pc.run({u"list"_s}), 1);
        QCOMPARE(pc.output, u"Not signed in. Run `yasbc cloud auth` first.\n"_s);
        pc.server.polls = 2;
        QCOMPARE(pc.run({u"auth"_s}), 0);
        QCOMPARE(pc.output,
                 u"\n  Your code: ABCD-1234\n  Approve it at: https://cloud.yasb.dev/device?code=ABCD\n\n"
                 "Waiting for you to approve in the browser. Ctrl-C to cancel.\nSigned in as e@example.com.\n"_s);
        QCOMPARE(pc.server.opened, QStringList{u"https://cloud.yasb.dev/device?code=ABCD"_s});
        QCOMPARE(pc.run({u"auth"_s}), 0);
        QCOMPARE(pc.output, u"Already signed in as e@example.com. Use `yasbc cloud logout` to switch.\n"_s);
        QCOMPARE(pc.run({u"status"_s}), 0);
        QCOMPARE(pc.output, u"Signed in as  e@example.com\nPlan          starter (active)\n"
                            "Storage       512.0 KB of 20.0 MB\nBackups       1\n"_s);
        QCOMPARE(pc.run({u"logout"_s}), 0);
        QCOMPARE(pc.output, u"Signed out.\n"_s);
        QCOMPARE(pc.server.tokens, QStringList());

        FakeCloud::signIn();
        pc.server.before = [](const testkit::HttpRequest &) { return testkit::HttpResponse{500}; };
        QCOMPARE(pc.run({u"logout"_s}), 0);
        QVERIFY(pc.output.contains(u"may still be listed"_s));
        QVERIFY(!cloud::Session().load());
    }

    void ctrlCWhileItWaits()
    {
        Pc pc;
        pc.server.polls = 1000;
        std::thread user([&] {
            QThread::msleep(300);
            pc.stop.request_stop();
        });
        QCOMPARE(pc.run({u"auth"_s}), 1);
        user.join();
        QVERIFY(pc.output.endsWith(u"\nCancelled.\n"_s));
        QVERIFY(!cloud::Session().load());
    }

    void theList()
    {
        Pc pc;
        FakeCloud::signIn();
        QCOMPARE(pc.run({u"list"_s}), 0);
        QCOMPARE(pc.output, u"You have no backups yet. Run `yasbc cloud backup`.\n"_s);
        pc.server.add(FIRST, u"a note that is longer than its column"_s);
        pc.server.add(SECOND, u"日本語のノートはここで切られます"_s);
        pc.server.backups[0].data[u"share"_s] = QJsonObject{{u"url"_s, u"https://cloud.yasb.dev/s/1"_s}};
        QCOMPARE(pc.run({u"list"_s}), 0);
        QCOMPARE(pc.output, u"ID            WHEN                  SIZE  PUBLIC  NOTE\n"
                            "aaaaaaaaaaaa  2026-08-01 10:20    1.5 KB  *       日本語のノートはここで切...\n"
                            "0123456789ab  2026-08-01 10:20    1.5 KB          a note that is longer th...\n"_s);
        QCOMPARE(pc.run({u"list"_s, u"-s"_s, u"nope"_s}), 0);
        QCOMPARE(pc.output, u"No backup matches 'nope'.\n"_s);
        QCOMPARE(pc.run({u"list"_s, u"-p"_s, u"3"_s}), 0);
        QCOMPARE(pc.output, u"Page 3 does not exist. There are 2, ending at page 1.\n"_s);
        QCOMPARE(pc.run({u"list"_s, u"-p"_s, u"x"_s}), 2);
        for (int number = 0; number < 60; ++number)
            pc.server.add(QString::number(number), u"n"_s);
        QCOMPARE(pc.run({u"list"_s, u"-p"_s, u"2"_s}), 0);
        QVERIFY(pc.output.endsWith(u"\n\nPage 2 of 2  -  51-62 of 62\n"_s));
        QCOMPARE(cli::columnsOf(u"aé日🎉"_s), 6);
    }

    void backupAndRestore()
    {
        Pc pc;
        FakeCloud::signIn();
        QCOMPARE(pc.run({u"backup"_s, u"-n"_s, u"mine"_s}), 0);
        QCOMPARE(pc.output, u"Backing up...\nUploading...\nBacked up.\n"_s);
        pc.server.backups[0].data[u"created_at"_s] = u"2026-08-01T10:20:30Z"_s;
        pc.home.config(u"config.yaml"_s, "changed");
        const QString question = u"Restore 2026-08-01 10:20 'mine'?\n"
                                 "YASB will stop and your configuration folder will be replaced by this backup.\n"
                                 "Anything added since is removed. A copy of the current one is saved first.\n"_s;
        pc.server.takeRequests();
        QCOMPARE(pc.run({u"restore"_s, u"latest"_s}), 1);
        QCOMPARE(pc.output, question + u"Continue? [y/N] \nNothing was changed.\n"_s);
        QCOMPARE(testkit::read(paths::configFile()), "changed");
        pc.server.bar.running = true;
        pc.server.bar.startsAgain = false;
        pc.answer = u"Y"_s;
        QCOMPARE(pc.run({u"restore"_s, u"latest"_s}), 0);
        QCOMPARE(pc.output, question
                                + u"Continue? [y/N] Y\nDownloading...\nRestoring...\nRestored 1 files.\n"
                                  "YASB did not restart. Start it with `yasbc start`.\n"_s);
        QCOMPARE(testkit::read(paths::configFile()), "bars: {}");

        const QString copies = pc.home.path(u"copies"_s);
        QCOMPARE(pc.run({u"save"_s, u"latest"_s, copies}), 0);
        QCOMPARE(pc.output, u"Downloading...\nSaving...\nSaved to %1\n"_s.arg(
                                QDir::toNativeSeparators(copies + u"/yasb-backup-2026-08-01-10-20-30"_s)));

        pc.server.account[u"access"_s] = QJsonObject{{u"can_read"_s, true}};
        QCOMPARE(pc.run({u"backup"_s}), 1);
        QCOMPARE(pc.output, u"An active subscription is required to create backups.\n"_s);
    }

    void oneBackup()
    {
        Pc pc;
        FakeCloud::signIn();
        QCOMPARE(pc.run({u"share"_s, u"latest"_s}), 1);
        QCOMPARE(pc.output, u"You have no backups yet.\n"_s);
        pc.server.add(FIRST, u"mine"_s);
        const QString id = FIRST.first(12), link = u"https://cloud.yasb.dev/s/1\n"_s;
        QCOMPARE(pc.run({u"unshare"_s, id}), 0);
        QCOMPARE(pc.output, u"That backup is not shared.\n"_s);
        QCOMPARE(pc.run({u"share"_s, id}), 0);
        QVERIFY(pc.output.startsWith(u"Anyone with this link"_s) && pc.output.endsWith(link));
        QCOMPARE(pc.run({u"share"_s, id}), 0);
        QCOMPARE(pc.output, link);
        QCOMPARE(pc.run({u"delete"_s, id}), 1);
        QCOMPARE(pc.output, u"Delete 2026-08-01 10:20 'mine'?\nThis removes it from YASB Cloud for good. Your "
                            "configuration is not touched.\nIts public link stops working too.\nContinue? [y/N] \n"
                            "Nothing was deleted.\n"_s);
        QCOMPARE(pc.run({u"unshare"_s, id}), 0);
        QCOMPARE(pc.output, u"Stopped sharing. That link no longer works.\n"_s);
        QCOMPARE(pc.run({u"delete"_s, id, u"-y"_s}), 0);
        QCOMPARE(pc.server.backups.size(), 0);
        QCOMPARE(pc.run({u"delete"_s, id, u"-y"_s}), 1);
        QCOMPARE(pc.output, u"There is no such backup\n"_s);

        pc.server.takeRequests();
        // These characters would change the URL
        for (const QString &wrong :
             {u"0123"_s, u"0123456789ab/share"_s, u"../../me"_s, u"0123456789AB"_s, u"0123456789ab\n"_s}) {
            QCOMPARE(pc.run({u"delete"_s, wrong, u"-y"_s}), 1);
            QVERIFY(pc.output.contains(u"is not a backup id"_s));
        }
        QCOMPARE(pc.server.takeRequests(), QStringList());
    }
};

YASB_TEST(TestCloudCli)
#include "tst_cloud_cli.moc"
