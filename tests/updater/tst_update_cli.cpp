#include "cli/update.h"
#include "fake_releases.h"
#include "support/fake_bar.h"

namespace {

struct Pc
{
    const testkit::Home home;
    testkit::FakeReleases server;
    testkit::FakeBar bar;
    std::stop_source stop;
    // Null means the end of the input
    QString answer;
    QString output;

    Pc()
    {
        const QByteArray folder = QDir::toNativeSeparators(home.path({})).toUtf8();
        qputenv("TEMP", folder);
        qputenv("TMP", folder);
        bar.running = true;
    }

    // Returns the exit code. The printed text is in output.
    int run(const QStringList &arguments, const QString &channel = u"stable"_s)
    {
        output.clear();
        bar.calls.clear();
        // Use another thread, because the server runs on this one
        auto code = std::async(std::launch::async, [&] {
            const cli::Terminal terminal{[this](const QString &text) { output += text + u'\n'; },
                                         [this](const QString &question) {
                                             output += question + u'\n';
                                             return answer;
                                         },
                                         false,
                                         [this](const QString &text, bool isLast) {
                                             if (isLast)
                                                 output += text + u'\n';
                                         }};
            return cli::runUpdate(cli::parse(cli::root(), arguments), server.outside(u"3.0.0"_s, channel),
                                  bar.process(), terminal, stop.get_token());
        });
        while (code.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready)
            QCoreApplication::processEvents();
        return code.get();
    }
};

const QStringList UPDATE{u"update"_s};

} // namespace

class TestUpdateCli : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void anUpdateIsInstalled()
    {
        Pc pc;
        pc.server.addStable(u"3.1.0"_s);
        // Enter without any text
        pc.answer = u""_s;
        QCOMPARE(pc.run(UPDATE), 0);
        QCOMPARE(pc.output, u"Checking for updates...\nFound YASB Reborn: Version 3.1.0\n"
                            "Changelog: https://github.com/amnweb/yasb/releases/latest\n"
                            "\nDo you want to continue with the update? (Y/n): \nDownload completed.\n"
                            "The installer is running, and starts YASB when it is done.\n"_s);
        QCOMPARE(pc.server.installed.size(), 1);
        // YASB is started by the installer
        QCOMPARE(pc.bar.calls, QStringList{u"stop"_s});
    }

    void nothingIsInstalledWithoutAYes()
    {
        Pc pc;
        pc.server.addStable(u"3.1.0"_s);
        for (const QString &answer : {QString(), u"n"_s, u"what"_s}) {
            pc.answer = answer;
            QCOMPARE(pc.run(UPDATE), 0);
            QVERIFY(pc.output.endsWith(u"Update canceled.\n"_s));
        }
        for (const QString &answer : {QString(), u""_s, u"n"_s}) {
            pc.answer = answer;
            QCOMPARE(pc.run({u"set-channel"_s, u"dev"_s}), 0);
            QVERIFY(pc.output.endsWith(u"Channel switch canceled.\n"_s));
        }
        QCOMPARE(pc.server.installed, QStringList());
        QCOMPARE(pc.bar.calls, QStringList());
    }

    void theNewestNeedsNothing()
    {
        Pc pc;
        pc.server.addStable(u"3.0.0"_s);
        QCOMPARE(pc.run(UPDATE), 0);
        QCOMPARE(pc.output, u"Checking for updates...\nYASB Reborn is already up to date (v3.0.0).\n"_s);
        QCOMPARE(pc.run({u"set-channel"_s, u"stable"_s}), 0);
        QCOMPARE(pc.output, u"You are already on the stable channel.\n"_s);
    }

    void theChannelIsSwitched()
    {
        Pc pc;
        pc.server.addRolling(u"dev"_s, u"abc1234"_s);
        pc.server.addStable(u"2.1.0"_s);
        pc.answer = u"y"_s;
        QCOMPARE(pc.run({u"set-channel"_s, u"dev"_s}), 0);
        QVERIFY(pc.output.contains(u"You are about to switch from stable to the dev channel."_s));
        QVERIFY(pc.output.contains(u"Bugs and instability may be present in the dev channel"_s));
        QVERIFY(pc.output.contains(u"Found New Dev Build (abc1234)\n"_s));
        // This can also install an older version, and it works for the build of a pull request
        QCOMPARE(pc.run({u"set-channel"_s, u"stable"_s}, u"pr-12"_s), 0);
        QVERIFY(!pc.output.contains(u"Bugs"_s));
        QCOMPARE(pc.server.installed.size(), 2);
        QVERIFY(pc.server.installed.last().startsWith(u"yasb-2.1.0-"_s));
    }

    void yasbStartsAgainWhenTheInstallerDoesNot()
    {
        Pc pc;
        pc.server.addStable(u"3.1.0"_s);
        pc.answer = u"y"_s;
        pc.server.installFailure = u"Could not start the installer."_s;
        QCOMPARE(pc.run(UPDATE), 1);
        QVERIFY(pc.output.endsWith(u"Could not start the installer.\n"_s));
        QCOMPARE(pc.bar.calls, (QStringList{u"stop"_s, u"start"_s}));
        // The bar keeps running if the installer isn't started
        pc.server.stillOpen = u"YASB Cloud is still running. Close it and try again."_s;
        QCOMPARE(pc.run(UPDATE), 1);
        QCOMPARE(pc.bar.calls, QStringList());
        pc.server.downloadStatus = 500;
        QCOMPARE(pc.run(UPDATE), 1);
        QCOMPARE(pc.bar.calls, QStringList());
    }

    void aYasbThatWasNotInstalledCannotChange()
    {
        Pc pc;
        QCOMPARE(pc.run(UPDATE, u"pr-12"_s), 1);
        QCOMPARE(pc.output, u"Automatic updates are disabled for PR builds.\n"_s);
        pc.server.isInstalled = false;
        QCOMPARE(pc.run(UPDATE), 1);
        QCOMPARE(pc.output, u"Install YASB to enable automatic updates.\n"_s);
        QCOMPARE(pc.run({u"set-channel"_s, u"dev"_s}), 1);
        QCOMPARE(pc.output, u"This YASB wasn't installed by its installer, so it can't switch channels.\n"_s);
        QCOMPARE(pc.server.checks, 0);
    }

    void ctrlCStopsTheDownload()
    {
        Pc pc;
        pc.server.addStable(u"3.1.0"_s);
        pc.server.downloadStatus = 0;
        pc.answer = u"y"_s;
        QTimer::singleShot(300, this, [&] { pc.stop.request_stop(); });
        QCOMPARE(pc.run(UPDATE), 1);
        QVERIFY(pc.output.endsWith(u"\nCanceled.\n"_s));
        QCOMPARE(pc.server.installed, QStringList());
        QCOMPARE(pc.bar.calls, QStringList());
    }
};

YASB_TEST(TestUpdateCli)
#include "tst_update_cli.moc"
