#include "app/about.h"
#include "app/app_window.h"
#include "core/background.h"
#include "core/json_file.h"
#include "fake_releases.h"
#include "updater/update.h"
#include "updater/update_check.h"
#include "updater/updater.h"

#include <QProcess>
#include <QSemaphore>

using testkit::FakeReleases;
using updater::Build;
using updater::Release;

namespace {

// Runs work on another thread, because the server runs on this one. Rethrows its exceptions.
template<typename Work>
auto inBackground(Work work)
{
    auto result = std::async(std::launch::async, std::move(work));
    while (result.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready)
        QCoreApplication::processEvents();
    return result.get();
}

QString failureOf(const std::function<void()> &work)
{
    return testkit::failureOf([&] { inBackground(work); });
}

QStringList savedInstallers()
{
    return testkit::entriesIn(QDir::tempPath() + u"/yasb-updates"_s);
}

} // namespace

class TestUpdater : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init() { QDir(paths::appData({})).removeRecursively(); }

    void buildsKnowTheirChannel()
    {
        const Build preview = Build::from(u"3.0.0"_s, u"preview-abc1234"_s);
        QCOMPARE(preview.channel, u"preview"_s);
        QCOMPARE(preview.commit, u"abc1234"_s);
        QCOMPARE(Build::from(u"3.0.0"_s, u"stable"_s).channel, u"stable"_s);
        QCOMPARE(Build::from(u"3.0.0"_s, u"pr-12"_s).channel, u"pr"_s);
    }

    void newerReleases_data()
    {
        QTest::addColumn<QString>("channel");
        QTest::addColumn<QString>("release");
        QTest::addColumn<bool>("isNewer");
        QTest::newRow("newer") << u"stable"_s << u"3.0.10"_s << true;
        QTest::newRow("same") << u"stable"_s << u"3.0.9"_s << false;
        QTest::newRow("same, written longer") << u"stable"_s << u"3.0.9.0"_s << false;
        QTest::newRow("older") << u"stable"_s << u"2.1.0"_s << false;
        QTest::newRow("next") << u"stable"_s << u"3.1"_s << true;
        QTest::newRow("other build") << u"dev-abc1234"_s << u"def5678"_s << true;
        QTest::newRow("this build") << u"dev-abc1234"_s << u"abc1234"_s << false;
    }
    void newerReleases()
    {
        QFETCH(const QString, channel);
        QFETCH(const QString, release);
        QFETCH(const bool, isNewer);
        const Build build = Build::from(u"3.0.9"_s, channel);
        QCOMPARE((Release{.channel = build.channel, .version = release}.isNewerThan(build)), isNewer);
    }

    void theNewestReleaseIsFound()
    {
        FakeReleases server;
        server.addStable(u"3.1.0"_s, u"What is new"_s);
        const auto found = inBackground([&] { return updater::findUpdate(server.outside()); });
        QVERIFY(found);
        QCOMPARE(found->version, u"3.1.0"_s);
        QCOMPARE(found->changelog, u"What is new"_s);
        QCOMPARE(found->title(), u"Version 3.1.0"_s);
        QCOMPARE(found->size, 200'000);
        QCOMPARE(found->installerName(), u"yasb-3.1.0-%1.msi"_s.arg(FakeReleases::architecture()));
        QVERIFY(!inBackground([&] { return updater::findUpdate(server.outside(u"3.1.0"_s)); }));

        server.addRolling(u"dev"_s, u"f9332be4"_s);
        const auto dev = inBackground([&] { return updater::findUpdate(server.outside(u"3.0.0"_s, u"dev-abc"_s)); });
        QVERIFY(dev);
        QCOMPARE(dev->title(), u"New Dev Build (f9332be4)"_s);
        QCOMPARE(failureOf([&] { updater::newestRelease(server.outside(), u"preview"_s); }),
                 u"There is no preview release."_s);
    }

    void theInstallerIsTheOneForThisPc()
    {
        FakeReleases server;
        server.addStable(u"3.1.0"_s);
        QJsonObject &release = server.releases[u"/latest"_s];
        const QJsonValue right = release[u"assets"_s][0];
        const QJsonArray others{server.asset(u"yasb-3.1.0-mips.msi"_s), server.asset(u"yasb-dev-x64.msi"_s),
                                server.asset(u"yasb-dev-aarch64.msi"_s), server.asset(u"notes.txt"_s)};
        QJsonArray all = others;
        all.append(right);
        release[u"assets"_s] = all;
        const Release found = inBackground([&] { return updater::newestRelease(server.outside(), u"stable"_s); });
        QCOMPARE(found.installerUrl, right[u"browser_download_url"_s].toString());
        release[u"assets"_s] = others;
        QCOMPARE(failureOf([&] { updater::newestRelease(server.outside(), u"stable"_s); }),
                 u"The stable release has no installer for %1."_s.arg(QLatin1StringView(settings::ARCHITECTURE)));
    }

    void anInstallerFromAnywhereElseIsRefused_data()
    {
        QTest::addColumn<QString>("url");
        QTest::addColumn<bool>("isRefused");
        QTest::newRow("YASB's") << u"https://github.com/amnweb/yasb/releases/download/v3.1.0/a-x64.msi"_s << false;
        QTest::newRow("server") << u"https://api.yasb.dev/a-x64.msi"_s << true;
        QTest::newRow("scheme") << u"http://github.com/amnweb/yasb/releases/download/v3.1.0/a-x64.msi"_s << true;
        QTest::newRow("owner") << u"https://github.com/someone/yasb/releases/download/v3.1.0/a-x64.msi"_s << true;
        QTest::newRow("host") << u"https://github.com.example.net/amnweb/yasb/releases/download/v3.1.0/a-x64.msi"_s
                              << true;
        QTest::newRow("up") << u"https://github.com/amnweb/yasb/releases/download/../a-x64.msi"_s << true;
        QTest::newRow("up further")
            << u"https://github.com/amnweb/yasb/releases/download/../../../someone/yasb/releases/download/v1/a.msi"_s
            << true;
        QTest::newRow("escaped") << u"https://github.com/amnweb/yasb/releases/download/%2e%2e/a-x64.msi"_s << true;
        QTest::newRow("backslash") << u"https://github.com/amnweb/yasb/releases/download/v1/..\\a-x64.msi"_s << true;
        QTest::newRow("query") << u"https://github.com/amnweb/yasb/releases/download/v3.1.0/a-x64.msi?from=x"_s << true;
        QTest::newRow("line") << u"https://github.com/amnweb/yasb/releases/download/v3.1.0/a-x64.msi\n"_s << true;
        QTest::newRow("program") << u"https://github.com/amnweb/yasb/releases/download/v3.1.0/a-x64.exe"_s << true;
        QTest::newRow("none") << QString() << true;
    }
    void anInstallerFromAnywhereElseIsRefused()
    {
        QFETCH(const QString, url);
        QFETCH(const bool, isRefused);
        FakeReleases server;
        server.addStable(u"3.1.0"_s);
        QJsonObject &release = server.releases[u"/latest"_s];
        QJsonObject asset = release[u"assets"_s][0].toObject();
        asset[u"browser_download_url"_s] = url;
        release[u"assets"_s] = QJsonArray{asset};
        updater::Outside outside = server.outside();
        outside.downloads = updater::Outside().downloads;
        if (isRefused)
            testkit::expectLog(QtWarningMsg, u"isn't from YASB"_s);
        QCOMPARE(failureOf([&] { updater::newestRelease(outside, u"stable"_s); }),
                 isRefused ? u"The installer isn't from YASB's GitHub releases."_s : QString());
    }

    void theCopyHelpsWhenGitHubDoesNotAnswer()
    {
        FakeReleases server;
        server.addStable(u"3.1.0"_s);
        server.addRolling(u"dev"_s, u"abc1234"_s);
        // The dev release can be in the field of the preview release
        server.mirror = {{u"stable_release"_s, server.releases[u"/latest"_s]},
                         {u"nightly_release"_s, server.releases[u"/tags/dev"_s]}};
        for (const int status : {403, 429, 500}) {
            server.gitHubStatus = status;
            QCOMPARE(inBackground([&] { return updater::newestRelease(server.outside(), u"stable"_s); }).version,
                     u"3.1.0"_s);
        }
        QCOMPARE(inBackground([&] { return updater::newestRelease(server.outside(), u"dev"_s); }).version,
                 u"abc1234"_s);
        QCOMPARE(failureOf([&] { updater::newestRelease(server.outside(), u"preview"_s); }),
                 u"There is no preview release."_s);
        server.mirror = {};
        QVERIFY(failureOf([&] {
                    updater::newestRelease(server.outside(), u"stable"_s);
                }).startsWith(u"Couldn't reach GitHub."_s));
    }

    void theDownloadReportsProgressAndKeepsTheFile()
    {
        FakeReleases server;
        server.installer = QByteArray(3'000'000, 'x');
        server.addStable(u"3.1.0"_s);
        const Release release = inBackground([&] { return updater::newestRelease(server.outside(), u"stable"_s); });
        testkit::write(QDir::tempPath() + u"/yasb-updates/yasb-2.0.0-x64.msi"_s, "old");
        QList<int> progress;
        const QString file = inBackground(
            [&] { return updater::download(release, [&](int percent) { progress.append(percent); }); });
        QCOMPARE(testkit::read(file), server.installer);
        // Only the latest installer is kept
        QCOMPARE(savedInstallers(), QStringList{release.installerName()});
        QCOMPARE(progress.last(), 100);
        QVERIFY(std::ranges::is_sorted(progress));
        QCOMPARE(std::ranges::adjacent_find(progress), progress.end());
    }

    void aBadDownloadLeavesNoFile_data()
    {
        QTest::addColumn<QByteArray>("received");
        QTest::addColumn<int>("status");
        QTest::addColumn<QString>("error");
        const QString damaged = u"The downloaded installer is damaged. Try again."_s;
        QTest::newRow("short") << QByteArray(1000, 'x') << 200 << damaged;
        QTest::newRow("changed") << QByteArray(200'000, 'y') << 200 << damaged;
        QTest::newRow("empty") << QByteArray() << 200 << damaged;
        QTest::newRow("error") << QByteArray("gone") << 404 << u"GitHub answered with an error (404)."_s;
    }
    void aBadDownloadLeavesNoFile()
    {
        QFETCH(const QByteArray, received);
        QFETCH(const int, status);
        QFETCH(const QString, error);
        FakeReleases server;
        server.addStable(u"3.1.0"_s);
        const Release release = inBackground([&] { return updater::newestRelease(server.outside(), u"stable"_s); });
        server.received = received;
        server.downloadStatus = status;
        QCOMPARE(failureOf([&] { updater::download(release, [](int) {}); }), error);
        QCOMPARE(savedInstallers(), QStringList());
    }

    void theChangelogIsEasyToRead_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("shown");
        const QString commit = u"0123456789abcdef0123456789abcdef01234567"_s;
        const QString yasb = u"https://github.com/amnweb/yasb"_s;
        QTest::newRow("image") << uR"(<img width="9" alt="a bar" src="https://x.y/a.png" />)"_s
                               << u"![a bar](https://x.y/a.png)"_s;
        QTest::newRow("image without a source") << u"<img alt='a'>"_s << u"<img alt='a'>"_s;
        QTest::newRow("commit") << u"fix in %1/commit/%2 now"_s.arg(yasb, commit)
                                << u"fix in [0123456](%1/commit/%2) now"_s.arg(yasb, commit);
        QTest::newRow("commit alone") << u"* fix "_s + commit + u"\n* more"_s
                                      << u"* fix [0123456](%1/commit/%2)\n* more"_s.arg(yasb, commit);
        QTest::newRow("pull request") << u"by @a in %1/pull/12"_s.arg(yasb)
                                      << u"by @a in [#12](%1/pull/12)"_s.arg(yasb);
        QTest::newRow("comparison") << u"%1/compare/v1...v2"_s.arg(yasb) << u"<%1/compare/v1...v2>"_s.arg(yasb);
        QTest::newRow("a link already") << u"[a](%1/pull/12) [b](%1/commit/%2)"_s.arg(yasb, commit)
                                        << u"[a](%1/pull/12) [b](%1/commit/%2)"_s.arg(yasb, commit);
        QTest::newRow("none") << QString() << u"_No changelog provided._"_s;
    }
    void theChangelogIsEasyToRead()
    {
        QFETCH(const QString, text);
        QFETCH(const QString, shown);
        Updater update({.channel = u"stable"_s, .version = u"3.1.0"_s, .changelog = text}, {}, [] {});
        QCOMPARE(update.changelog(), QString());
        update.loadChangelog();
        QTRY_COMPARE(update.changelog(), shown);
    }

    void theInstallerStartsAndYasbExits()
    {
        FakeReleases server;
        server.addStable(u"3.1.0"_s);
        const Release release = inBackground([&] { return updater::newestRelease(server.outside(), u"stable"_s); });
        int exits = 0;
        Updater update(release, server.outside(), [&] { ++exits; });
        QCOMPARE(update.heading(), u"Version 3.1.0 - "_s + QLatin1StringView(settings::ARCHITECTURE));
        QCOMPARE(update.state(), u"ready"_s);
        update.download();
        update.download();
        QCOMPARE(update.state(), u"downloading"_s);
        QTRY_COMPARE(exits, 1);
        QCOMPARE(update.state(), u"installing"_s);
        QCOMPARE(update.status(), u"Download complete. Launching installer..."_s);
        QCOMPARE(server.installed, QStringList{release.installerName()});
        QCOMPARE(server.content, server.installer);
        // Too late to cancel
        update.cancel();
        QCOMPARE(update.state(), u"installing"_s);
    }

    void whatGoesWrongLetsTheUserTryAgain()
    {
        FakeReleases server;
        server.addStable(u"3.1.0"_s);
        const Release release = inBackground([&] { return updater::newestRelease(server.outside(), u"stable"_s); });
        int exits = 0;
        Updater update(release, server.outside(), [&] { ++exits; });
        server.downloadStatus = 503;
        update.download();
        QTRY_COMPARE(update.status(), u"Update failed: GitHub answered with an error (503)."_s);
        QCOMPARE(update.state(), u"ready"_s);
        server.downloadStatus = 200;
        server.stillOpen = u"YASB Cloud is still running. Close it and try again."_s;
        update.download();
        QTRY_COMPARE(update.status(), u"Update failed: "_s + server.stillOpen);
        QCOMPARE(server.installed, QStringList());
        server.stillOpen.clear();
        server.installFailure = u"No."_s;
        update.download();
        QTRY_COMPARE(update.status(), u"Update failed: No."_s);
        QCOMPARE(exits, 0);
        server.installFailure.clear();
        update.download();
        QTRY_COMPARE(exits, 1);
    }

    void aDownloadCanBeCancelled()
    {
        FakeReleases server;
        server.addStable(u"3.1.0"_s);
        const Release release = inBackground([&] { return updater::newestRelease(server.outside(), u"stable"_s); });
        // The server never responds
        server.downloadStatus = 0;
        int exits = 0;
        Updater update(release, server.outside(), [&] { ++exits; });
        update.cancel();
        QCOMPARE(update.state(), u"ready"_s);
        update.download();
        QTest::qWait(50);
        update.cancel();
        QCOMPARE(update.status(), u"Cancelling download..."_s);
        QTRY_COMPARE(update.state(), u"ready"_s);
        QCOMPARE(update.status(), u"Download cancelled."_s);
        QCOMPARE(savedInstallers(), QStringList());
        QCOMPARE(exits, 0);

        // Closing the window also cancels the download
        auto closed = std::make_unique<Updater>(release, server.outside(), [&] { ++exits; });
        closed->download();
        QTest::qWait(50);
        closed.reset();
        QTest::qWait(100);
        QCOMPARE(exits, 0);
        QCOMPARE(server.installed, QStringList());
    }

    void aNewReleaseIsToldOnce()
    {
        FakeReleases server;
        server.addStable(u"3.1.0"_s);
        const QString state = paths::appData(u"update_check.json"_s);
        {
            UpdateCheck check(server.outside());
            QSignalSpy found(&check, &UpdateCheck::found);
            check.start();
            QTRY_COMPARE(found.size(), 1);
            QTRY_COMPARE(server.toasts, QStringList{u"New version 3.1.0 is available!"_s});
            QCOMPARE(check.release()->version, u"3.1.0"_s);
        }
        // There is no second check within an hour after a restart
        UpdateCheck check(server.outside());
        check.start();
        QTest::qWait(50);
        QCOMPARE(server.checks, 1);
        QJsonObject saved = readJson(state);
        QCOMPARE(saved[u"told"_s], u"3.1.0"_s);
        saved[u"checked"_s] = 0;
        writeJson(state, saved);
        check.check();
        QTRY_COMPARE(server.checks, 2);
        QTRY_VERIFY(check.release());
        QTRY_VERIFY(readJson(state)[u"checked"_s].toDouble() > 0);
        QCOMPARE(server.toasts.size(), 1);
        // The user is notified about the next version
        server.addStable(u"3.2.0"_s);
        saved = readJson(state);
        saved[u"checked"_s] = 0;
        writeJson(state, saved);
        check.check();
        QTRY_COMPARE(server.toasts.size(), 2);
    }

    void theWindowOpensForAClick()
    {
        FakeReleases server;
        UpdateCheck check(server.outside());
        QSignalSpy opened(&check, &UpdateCheck::openRequested);
        // There is no newer version, because it was installed in the meantime
        server.addStable(u"3.0.0"_s);
        check.open();
        QTRY_COMPARE(server.checks, 1);
        QTest::qWait(50);
        QCOMPARE(opened.size(), 0);
        server.addStable(u"3.1.0"_s);
        // The first check can still be running, and a click doesn't start another one until it has ended
        QTRY_VERIFY((check.open(), !opened.isEmpty()));
        // The version is known now, so the window opens without a check
        const qsizetype before = opened.size();
        check.open();
        QCOMPARE(opened.size(), before + 1);
        QCOMPARE(server.checks, 2);
        QCOMPARE(server.toasts, QStringList());
    }

    void aYasbThatWasNotInstalledIsNotChecked()
    {
        FakeReleases server;
        server.addStable(u"3.1.0"_s);
        server.isInstalled = false;
        UpdateCheck copy(server.outside());
        copy.start();
        About about(server.outside());
        QCOMPARE(about.updateState(), u"unsupported"_s);
        QCOMPARE(about.unsupportedReason(), u"Install YASB to enable automatic updates."_s);
        about.checkForUpdates();
        server.isInstalled = true;
        UpdateCheck pullRequest(server.outside(u"3.0.0"_s, u"pr-12"_s));
        pullRequest.start();
        QCOMPARE(About(server.outside(u"3.0.0"_s, u"pr-12"_s)).unsupportedReason(),
                 u"Automatic updates are disabled for PR builds."_s);
        QTest::qWait(50);
        QCOMPARE(server.checks, 0);
    }

    void anUpdateOpensOnTheSecondClickInAbout()
    {
        FakeReleases server;
        server.addStable(u"3.1.0"_s);
        About about(server.outside());
        QSignalSpy requested(&about, &About::updateRequested);
        QCOMPARE(about.updateState(), u"idle"_s);
        about.checkForUpdates();
        QCOMPARE(about.updateState(), u"checking"_s);
        QTRY_COMPARE(about.updateState(), u"available"_s);
        QCOMPARE(requested.size(), 0);
        about.checkForUpdates();
        QCOMPARE(requested.size(), 1);
        QCOMPARE(requested.first().first().value<QVariant>().value<Release>().version, u"3.1.0"_s);

        About newest(server.outside(u"3.1.0"_s));
        newest.checkForUpdates();
        QTRY_COMPARE(newest.updateState(), u"latest"_s);
        QTRY_COMPARE(newest.updateState(), u"idle"_s);
        server.gitHubStatus = 500;
        newest.checkForUpdates();
        QTRY_COMPARE(newest.updateState(), u"failed"_s);
    }

    void theWindowsLoad()
    {
        testkit::failOnWarnings();
        // Offscreen windows have no frame from Windows
        testkit::expectLog(QtWarningMsg, u"Could not enable Mica"_s);
        testkit::expectLog(QtWarningMsg, u"Could not enable Mica"_s);
        FakeReleases server;
        server.addStable(u"3.1.0"_s, u"## Fixed\n* a thing"_s);
        const Release release = inBackground([&] { return updater::newestRelease(server.outside(), u"stable"_s); });
        QQmlEngine engine;
        auto *update = new Updater(release, server.outside(), [] {});
        const QWindow *window = appwindow::show(&engine, u"Yasb.Common"_s, u"UpdateWindow"_s,
                                                {{u"updater"_s, QVariant::fromValue(update)}});
        QVERIFY(window != nullptr);
        QCOMPARE(update->parent(), window);
        QTRY_VERIFY(!update->changelog().isEmpty());
        auto *about = new About(server.outside());
        const QVariantMap properties{{u"about"_s, QVariant::fromValue(about)}};
        QVERIFY(appwindow::show(&engine, u"Yasb.Common"_s, u"AboutWindow"_s, properties) != nullptr);
        QTest::qWait(50);
        appwindow::closeAll();
    }

    void onlyThisYasbsProgramsAreEnded()
    {
        const auto start = [this](QProcess &process, const QString &folder) {
            const QString program = m_home.path(folder + u"/yasbc.exe"_s);
            QDir().mkpath(QFileInfo(program).path());
            // Waits without a window for a signal. Only one program can wait for the same one.
            QFile::copy(qEnvironmentVariable("SystemRoot") + u"/System32/waitfor.exe"_s, program);
            const QString signal = u"YasbTest%1%2"_s.arg(folder).arg(QCoreApplication::applicationPid());
            process.start(program, {u"/t"_s, u"120"_s, signal});
            return process.waitForStarted();
        };
        QProcess own, other;
        QVERIFY(start(own, u"own"_s));
        QVERIFY(start(other, u"other"_s));
        updater::closeOtherPrograms(m_home.path(u"own"_s), std::chrono::milliseconds(200));
        QVERIFY(own.waitForFinished(int(std::chrono::milliseconds(testkit::LONGEST_WAIT).count())));
        QCOMPARE(other.state(), QProcess::Running);
        other.kill();
        other.waitForFinished();
    }

    void yasbStartsAgainAfterTheInstaller_data()
    {
        QTest::addColumn<int>("exitCode");
        QTest::addColumn<bool>("isThere");
        QTest::newRow("installed") << 0 << true;
        QTest::newRow("cancelled") << 1602 << true;
        QTest::newRow("moved") << 0 << false;
    }
    void yasbStartsAgainAfterTheInstaller()
    {
        QFETCH(const int, exitCode);
        QFETCH(const bool, isThere);
        // Uses copies of this test as the programs. They log how they were started, see main().
        QTemporaryDir temporary;
        const QString folder = temporary.filePath(u"a & b"_s), log = temporary.filePath(u"log.txt"_s);
        QDir().mkpath(folder);
        const auto add = [&](const QString &name) {
            const QString program = folder + u'/' + name;
            QFile::copy(QCoreApplication::applicationFilePath(), program);
            return program;
        };
        const QString installer = add(u"msiexec.exe"_s);
        const QString yasb = isThere ? add(u"yasb.exe"_s) : folder + u"/yasb.exe"_s;
        add(u"yasbc.exe"_s);
        QProcess process;
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(u"PATH"_s, QDir::toNativeSeparators(folder) + u';' + environment.value(u"PATH"_s));
        environment.insert(u"YASB_TEST_LOG"_s, log);
        environment.insert(u"YASB_TEST_EXIT"_s, QString::number(exitCode));
        process.setProcessEnvironment(environment);
        process.setProgram(qEnvironmentVariable("ComSpec"));
        process.setNativeArguments(
            u"/d /s /c \"%1\""_s.arg(updater::installCommand(folder + u"/new.msi"_s, yasb, installer)));
        process.setCreateProcessArgumentsModifier(
            [](QProcess::CreateProcessArguments *arguments) { arguments->flags |= CREATE_NO_WINDOW; });
        process.start();
        const QString installed = u"msiexec /i %1 /passive /norestart\n"_s.arg(
            QDir::toNativeSeparators(folder + u"/new.msi"_s));
        const QString started = isThere ? u"yasb\n"_s : u"yasbc start\n"_s;
        QTRY_COMPARE(QString::fromUtf8(testkit::read(log)), installed + started);
        QTRY_COMPARE(process.state(), QProcess::NotRunning);
        // Windows releases the file shortly after the process has ended
        QTRY_VERIFY(temporary.remove());
    }

private:
    testkit::Home m_home;
    // The installers are saved in this folder
    const bool m_temp = [this] {
        QDir().mkpath(m_home.path(u"temp"_s));
        const QByteArray folder = QDir::toNativeSeparators(m_home.path(u"temp"_s)).toUtf8();
        return qputenv("TEMP", folder) && qputenv("TMP", folder);
    }();
};

int main(int argc, char *argv[])
{
    if (const QString log = qEnvironmentVariable("YASB_TEST_LOG"); !log.isEmpty()) {
        QStringList line{QFileInfo(QString::fromLocal8Bit(argv[0])).completeBaseName()};
        for (int index = 1; index < argc; ++index)
            line.append(QString::fromLocal8Bit(argv[index]));
        QFile file(log);
        const bool isWritten = file.open(QIODevice::Append) && file.write(line.join(u' ').toUtf8() + '\n') > 0;
        return isWritten ? qEnvironmentVariableIntValue("YASB_TEST_EXIT") : -1;
    }
    return testkit::run<TestUpdater>(argc, argv);
}
#include "tst_updater.moc"
