#include "addons/addon_settings.h"
#include "addons/settings_copy.h"
#include "config/widget_files.h"
#include "core/files.h"
#include "core/zip_file.h"
#include "fake_web.h"

using background::Failure;
using testkit::entriesIn;
using testkit::failureOf;
using testkit::FakeWeb;

class TestInstaller : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void zipFiles()
    {
        const QByteArray big(300000, 'x');
        const auto files = zip::read(zip::make({{u"a.txt"_s, "a"}, {u"icons/ü.svg"_s, big}, {u"empty"_s, ""}}));
        QCOMPARE(files.keys(), (QStringList{u"a.txt"_s, u"empty"_s, u"icons/ü.svg"_s}));
        QCOMPARE(files[u"icons/ü.svg"_s], big);
        // Paths that other programs could write
        for (const QByteArray &path :
             {"../evil.txt", "a/../ev.txt", "/evil23.txt", "C:/evi3.txt", "a\\..\\ev.txt", "a.txt:strea"}) {
            QCOMPARE(path.size(), 11);
            const QByteArray archive = zip::make({{u"good567.txt"_s, "x"}}).replace("good567.txt", path);
            QVERIFY2(failureOf([&] { zip::read(archive); }).contains(u"isn't allowed"_s), path.constData());
        }
        QVERIFY(!failureOf([] { zip::read("not a zip"); }).isEmpty());
        const QByteArray whole = zip::make({{u"a.txt"_s, big}});
        QVERIFY(!failureOf([&] { zip::read(whole.first(whole.size() / 2)); }).isEmpty());
        QByteArray damaged = whole;
        damaged[60] = char(damaged[60] ^ 0xFF);
        QVERIFY(!failureOf([&] { zip::read(damaged); }).isEmpty());
    }

    void foldersWithLinks()
    {
        const testkit::Home home;
        const QString mine = home.path(u"mine"_s), folder = home.path(u"folder"_s);
        QVERIFY(testkit::write(mine + u"/keep.txt"_s, "keep"));
        QVERIFY(testkit::write(folder + u"/sub/a.txt"_s, "a"));
        QCOMPARE(
            QProcess::execute(u"cmd"_s, {u"/c"_s, u"mklink"_s, u"/J"_s, QDir::toNativeSeparators(folder + u"/link"_s),
                                         QDir::toNativeSeparators(mine)}),
            0);
        QCOMPARE(files::in(folder), QStringList{u"sub/a.txt"_s});
        // Only the link is removed
        QVERIFY(files::remove(folder));
        QVERIFY(!QFileInfo::exists(folder));
        QCOMPARE(testkit::read(mine + u"/keep.txt"_s), "keep");
    }

    void installingAndUpdating()
    {
        const testkit::Home home;
        FakeWeb web;
        web.publish(u"someone.note"_s, u"theme"_s, {1, 2});
        addons::Installer installer(web.web(), testkit::stoppedBar());
        const QString folder = addons::folderFor(u"someone.note"_s, addons::Type::Theme);
        installer.installRelease(web.entry(), addons::Repository::release(web.entry(), 1));
        QCOMPARE(testkit::read(folder + u"/Note.qml"_s), "// v1\n");
        QCOMPARE(files::in(folder),
                 (QStringList{u".install.json"_s, u"Note.qml"_s, u"icons/a.svg"_s, u"manifest.json"_s}));
        QCOMPARE(addons::installed().size(), 1);
        QCOMPARE(addons::installed()[0].id, u"someone.note"_s);
        QCOMPARE(addons::installed()[0].type, addons::Type::Theme);
        QVERIFY(!addons::isChanged(folder));

        const QJsonObject manifest = *addons::manifestIn(folder);
        QCOMPARE(installer.newer(folder, manifest).version, 2);
        // Files that don't exist in the new version are removed
        QVERIFY(testkit::write(folder + u"/icons/old.svg"_s, "x"));
        QVERIFY(addons::isChanged(folder));
        QCOMPARE(installer.update(folder, manifest).text(), u"updated to v2"_s);
        QCOMPARE(testkit::read(folder + u"/Note.qml"_s), "// v2\n");
        QVERIFY(!QFileInfo::exists(folder + u"/icons/old.svg"_s));
        QVERIFY(!addons::isChanged(folder));
        QCOMPARE(installer.newer(folder, *addons::manifestIn(folder)).why, u"up to date"_s);
        QCOMPARE(entriesIn(paths::configDir() + u"/themes"_s), QStringList{u"someone.note"_s});
    }

    void whatFailsLeavesTheAddonAsItWas()
    {
        const testkit::Home home;
        FakeWeb web;
        web.publish(u"someone.note"_s, u"widget"_s, {1, 2});
        addons::Installer installer(web.web(), testkit::stoppedBar());
        const QString folder = addons::folderFor(u"someone.note"_s, addons::Type::Widget),
                      file = folder + u"/Note.qml"_s;
        const auto install = [&](int version) {
            return failureOf(
                [&] { installer.installRelease(web.entry(), addons::Repository::release(web.entry(), version)); });
        };
        QCOMPARE(install(1), QString());
        {
            // Simulates another program that has the file open
            const HANDLE open = CreateFileW(win::wide(file), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0,
                                            nullptr);
            QVERIFY(install(2).contains(u"is in use, so nothing was changed"_s));
            CloseHandle(open);
        }
        web.put(testkit::RAW + u"widgets/someone/note/2/note.zip"_s, "changed");
        QCOMPARE(install(2), u"the download of v2 does not match its sha256 in index.json"_s);
        QCOMPARE(testkit::read(file), "// v1\n");
        QVERIFY(!addons::isChanged(folder));
        QCOMPARE(entriesIn(paths::widgetsDir()), QStringList{u"someone.note"_s});
    }

    void installsAreCounted()
    {
        const testkit::Home home;
        FakeWeb web;
        web.publish(u"someone.note"_s, u"widget"_s, {1, 2});
        const auto install = [&](int version) {
            // The destructor waits until the install has been counted
            addons::Installer(web.web(), testkit::stoppedBar())
                .installRelease(web.entry(), addons::Repository::release(web.entry(), version));
            return web.takePosts();
        };
        const auto post = [](const QString &kind, int version) {
            return QStringList{
                uR"(https://api.yasb.dev/addons/installs {"id":"someone.note","kind":"%1","version":%2})"_s.arg(kind)
                    .arg(version)};
        };
        QCOMPARE(install(1), post(u"install"_s, 1));
        QCOMPARE(install(2), post(u"update"_s, 2));
        QVERIFY(addons::Settings{.countInstalls = false}.save());
        QCOMPARE(install(1), QStringList());
    }

    void aConfigReplacesTheUsersWhichIsSavedFirst()
    {
        const testkit::Home home;
        const QString config = paths::configDir(), backups = config + u"-backups"_s;
        for (const QString &name :
             {u"config.yaml"_s, u".env"_s, u"yasb.log"_s, u"yasb.log.1"_s, u".git/HEAD"_s, u"widgets/Mine/Mine.qml"_s})
            home.config(name, name.toUtf8());
        const QStringList before = files::in(config);
        QStringList calls;
        bool running = true;
        const BarProcess bar{[&] { return running; }, [&] { calls.append(u"stop"_s), running = false; },
                             [&] {
                                 calls.append(u"start"_s);
                                 return running = true;
                             }};
        FakeWeb web;
        web.publish(u"someone.frame"_s, u"config"_s, {1, 2});
        addons::Installer installer(web.web(), bar);
        const auto install = [&](int version) {
            return installer.installRelease(web.entry(), addons::Repository::release(web.entry(), version));
        };

        {
            const HANDLE open = CreateFileW(win::wide(config + u"/widgets/Mine/Mine.qml"_s), GENERIC_READ,
                                            FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
            const QString failure = failureOf([&] { install(1); });
            CloseHandle(open);
            QVERIFY2(failure.contains(u"Mine.qml is in use, so nothing was changed"_s), qPrintable(failure));
        }
        QCOMPARE(files::in(config), before);
        QCOMPARE(entriesIn(home.path({})), (QStringList{u"config"_s, u"local"_s}));
        QCOMPARE(calls, (QStringList{u"stop"_s, u"start"_s}));

        const QString backup = install(1);
        QCOMPARE(calls.size(), 4);
        QCOMPARE(files::in(config), (QStringList{u".env"_s, u".git/HEAD"_s, u"Frame.qml"_s, u"icons/a.svg"_s,
                                                 u"manifest.json"_s, u"yasb.log"_s, u"yasb.log.1"_s}));
        QVERIFY(QFileInfo(backup).fileName().startsWith(u"backup_mine_"_s));
        const auto saved = zip::read(testkit::read(backup));
        QCOMPARE(saved.keys(), (QStringList{u"config.yaml"_s, u"widgets/Mine/Mine.qml"_s}));
        QCOMPARE(saved[u"widgets/Mine/Mine.qml"_s], "widgets/Mine/Mine.qml");
        // There are no other files next to it
        QCOMPARE(entriesIn(home.path({})), (QStringList{u"config"_s, u"config-backups"_s, u"local"_s}));

        QCOMPARE(addons::installed()[0].id, u"someone.frame"_s);
        QVERIFY(QFileInfo(install(2)).fileName().startsWith(u"backup_someone.frame_"_s));
        QCOMPARE(entriesIn(backups).size(), 2);
        QStringList counted;
        QTRY_COMPARE((counted += web.takePosts()).size(), 2);
    }

    void aConfigThatCannotBeSavedIsNotReplaced()
    {
        const testkit::Home home;
        home.config(u"config.yaml"_s, "mine");
        // A file at the path of the backup folder
        QVERIFY(testkit::write(paths::configDir() + u"-backups"_s, "a file"));
        FakeWeb web;
        web.publish(u"someone.frame"_s, u"config"_s, {1});
        addons::Installer installer(web.web(), testkit::stoppedBar());
        QVERIFY(!failureOf([&] {
                     installer.installRelease(web.entry(), addons::Repository::release(web.entry()));
                 }).isEmpty());
        QCOMPARE(files::in(paths::configDir()), QStringList{u"config.yaml"_s});
        QCOMPARE(entriesIn(home.path({})).size(), 3);
    }

    void aBarThatDoesNotStopKeepsItsConfig()
    {
        const testkit::Home home;
        home.config(u"config.yaml"_s, "mine");
        const BarProcess bar{[] { return true; }, [] { throw Failure{u"YASB did not stop"_s}; }, [] { return true; }};
        QCOMPARE(failureOf([&] { addons::replaceConfig({{u"a"_s, "b"}}, u"mine"_s, bar); }), u"YASB did not stop"_s);
        QCOMPARE(files::in(paths::configDir()), QStringList{u"config.yaml"_s});
    }

    void fromGithub()
    {
        const testkit::Home home;
        FakeWeb web;
        web.publish(u"amnweb.clock"_s, u"widget"_s, {1});
        addons::Installer installer(web.web(), testkit::stoppedBar());
        const QString link = u"https://github.com/Someone/my-note"_s;
        const QJsonObject good{{u"id"_s, u"someone.note"_s},
                               {u"type"_s, u"widget"_s},
                               {u"title"_s, u"Note"_s},
                               {u"description"_s, u"A note"_s},
                               {u"version"_s, 1}};
        zip::Files extra;
        const auto push = [&](QJsonObject manifest, const QJsonObject &changes = {}) {
            for (auto change = changes.begin(); change != changes.end(); ++change)
                manifest[change.key()] = change.value();
            web.put(u"https://raw.githubusercontent.com/Someone/my-note/HEAD/manifest.json"_s,
                    testkit::toJson(manifest));
            zip::Files files = extra;
            files.insert({{u"my-note-abc/Note.qml"_s, "v" + QByteArray::number(manifest[u"version"_s].toInt())},
                          {u"my-note-abc/.github/a.yaml"_s, "x"},
                          {u"my-note-abc/icons/.hidden"_s, "x"},
                          {u"my-note-abc/icons/a.svg"_s, "x"},
                          {u"my-note-abc/manifest.json"_s, testkit::toJson(manifest)}});
            web.put(link + u"/archive/HEAD.zip"_s, zip::make(files));
        };
        for (const QJsonObject &change :
             {QJsonObject{{u"id"_s, u"amnweb.note"_s}}, QJsonObject{{u"id"_s, u"someone.No"_s}},
              QJsonObject{{u"type"_s, u"script"_s}}, QJsonObject{{u"title"_s, u"a\033[2Jb"_s}},
              QJsonObject{{u"title"_s, u"a\nb"_s}}, QJsonObject{{u"version"_s, u"1"_s}},
              QJsonObject{{u"version"_s, 1.5}}}) {
            push(good, change);
            QVERIFY2(!failureOf([&] { installer.linkManifest(link); }).isEmpty(), testkit::toJson(change).constData());
        }
        QVERIFY(failureOf([&] { installer.linkManifest(u"https://example.com/a/b"_s); }).startsWith(u"only GitHub"_s));
        QCOMPARE(failureOf([&] { installer.linkManifest(u"https://github.com/someone/none"_s); }),
                 u"it has no manifest.json, or is private"_s);
        QCOMPARE(addons::cleanLink(u" https://github.com/a/b.git/ "_s), u"https://github.com/a/b"_s);

        push(good);
        const QJsonObject manifest = installer.linkManifest(link);
        QCOMPARE(failureOf([&] { installer.checkNotOfficial(manifest); }), QString());
        QVERIFY(failureOf([&] {
                    installer.checkNotOfficial({{u"id"_s, u"amnweb.clock"_s}});
                }).startsWith(u"amnweb.clock is already an addon in yasb-addons"_s));
        extra = {{u"my-note-abc/run.EXE"_s, "x"}};
        push(good);
        QCOMPARE(failureOf([&] { installer.installLink(link, manifest); }),
                 u"addons can't include .exe or .dll files: run.EXE"_s);
        extra.clear();
        push(good, {{u"version"_s, 2}});
        QVERIFY(failureOf([&] { installer.installLink(link, manifest); }).contains(u"has just changed"_s));

        push(good);
        installer.installLink(link, manifest);
        const QString folder = addons::folderFor(u"someone.note"_s, addons::Type::Widget);
        QCOMPARE(files::in(folder),
                 (QStringList{u".install.json"_s, u"Note.qml"_s, u"icons/a.svg"_s, u"manifest.json"_s}));
        const QJsonObject own = *addons::manifestIn(folder);
        QCOMPARE(addons::sourceOf(own), u"Someone/my-note"_s);
        QCOMPARE(installer.newer(folder, own).why, u"up to date"_s);
        push(good, {{u"version"_s, 2}});
        QCOMPARE(installer.newer(folder, own).version, 2);
        QCOMPARE(installer.update(folder, own).version, 2);
        QCOMPARE(testkit::read(folder + u"/Note.qml"_s), "v2");
        push(good, {{u"id"_s, u"someone.other"_s}});
        QVERIFY(installer.newer(folder, own).why.contains(u"now holds the widget someone.other"_s));
        // These installs aren't counted
        QVERIFY(web.takePosts().isEmpty());
    }

    void onlyWhatYasbInstalledIsListed()
    {
        const testkit::Home home;
        home.widget(u"Mine"_s, "Item {}");
        home.widget(u"someone.own"_s, "Item {}");
        home.config(u"widgets/someone.own/manifest.json"_s, R"({"id": "someone.own"})");
        QVERIFY(addons::installed().isEmpty());
        addons::writeFilesList(paths::widgetsDir() + u"/someone.own"_s);
        QCOMPARE(addons::installed().size(), 1);
        // A copy with a different name belongs to the user
        home.widget(u"someone.copy"_s, "Item {}");
        home.config(u"widgets/someone.copy/manifest.json"_s, R"({"id": "someone.own"})");
        addons::writeFilesList(paths::widgetsDir() + u"/someone.copy"_s);
        QCOMPARE(addons::installed().size(), 1);
    }

    void theIndexIsReadOnce()
    {
        FakeWeb web;
        web.setOffline(true);
        addons::Repository repository(web.web());
        for (int time = 0; time < 3; ++time)
            QCOMPARE(failureOf([&] { repository.index(); }), u"could not reach the server"_s);
        // One request to GitHub and one to the mirror
        QCOMPARE(web.takeAsked().size(), 2);
        web.setOffline(false);
        web.publish(u"someone.note"_s, u"widget"_s, {1});
        web.blockGithub();
        repository.forget();
        QCOMPARE(repository.index().keys(), QStringList{u"someone.note"_s});
        QCOMPARE(repository.source() + u'/', testkit::MIRROR);
        web.putIndex({{u"disabled"_s, u"Back soon"_s}});
        web.blockGithub();
        repository.forget();
        QCOMPARE(failureOf([&] { repository.index(); }),
                 u"every addon is disabled in yasb-addons for now: Back soon"_s);
    }

    void aCopyIsKeptOfWhatChangesRarely()
    {
        const testkit::Home home;
        FakeWeb web;
        const addons::Repository repository(web.web());
        const QString url = testkit::MIRROR + u"summary.json"_s, saved = paths::appData(u"addons/summary.json"_s);
        const auto month = [&] { return repository.popularity()[u"a.b"_s].month; };
        const auto answer = [&](int number) {
            web.put(url, u"{\"addons\": {\"a.b\": {\"last_7_days\": 1, \"last_30_days\": %1}}}"_s.arg(number).toUtf8());
        };
        const auto grow = [&](int hours) {
            QFile file(saved);
            return file.open(QIODevice::ReadWrite)
                   && file.setFileTime(QDateTime::currentDateTime().addSecs(-3600 * hours),
                                       QFileDevice::FileModificationTime);
        };
        QVERIFY(!failureOf([&] { repository.popularity(); }).isEmpty());
        answer(1);
        QCOMPARE(month(), 1);
        answer(2);
        QCOMPARE(month(), 1);
        QVERIFY(grow(13));
        QCOMPARE(month(), 2);
        // An invalid response doesn't replace the file
        web.put(url, R"({"error": "busy"})");
        QVERIFY(grow(13));
        QCOMPARE(month(), 2);
        web.setOffline(true);
        QCOMPARE(month(), 2);
    }

    void anAvatarStaysInItsFolder()
    {
        const testkit::Home home;
        FakeWeb web;
        const addons::Repository repository(web.web());
        for (const QString &author : {u""_s, u"../a"_s, u"..\\a"_s, u"a/b"_s, u"C:a"_s, u"a#b"_s, u"john\n"_s})
            QVERIFY(failureOf([&] { repository.avatar(author); }).contains(u"not a name"_s));
        web.put(u"https://github.com/nul.png?size=168"_s, "picture");
        const QString file = repository.avatar(u"nul"_s);
        QCOMPARE(file, paths::appData(u"addons/avatars/github-nul.png"_s));
        QCOMPARE(testkit::read(file), "picture");
    }

    void aSettingsCopySetsEveryOption()
    {
        const QString widget = QString::fromUtf8(testkit::read(QStringLiteral(TEST_DATA) + u"/Thing.qml"_s));
        const auto copy = addons::settingsCopy(u"Thing"_s, widget);
        QVERIFY(copy);
        QCOMPARE(*copy, QString::fromUtf8(testkit::read(QStringLiteral(TEST_DATA) + u"/ThingCopy.qml"_s))
                            .replace(u"\r\n"_s, u"\n"_s));
        QVERIFY(!addons::settingsCopy(u"Thing"_s, u"import QtQuick\n\nItem {}\n"_s));

        QString old = *copy;
        old.replace(u"title: settings.label"_s, u"title: \"Mine\""_s);
        old.replace(u"    settings {\n"_s, u"    settings {\n        gone: 1\n"_s);
        old.replace(u"    }\n}\n"_s, u"    }\n    visible: false\n}\n"_s);
        const auto fresh = addons::refreshCopy(u"Thing"_s, old, widget);
        QVERIFY(fresh);
        QCOMPARE(fresh->dropped, QStringList{u"gone"_s});
        QVERIFY(fresh->text.contains(u"        title: \"Mine\"\n"_s)
                && fresh->text.endsWith(u"    }\n    visible: false\n}\n"_s));
        // A copy that was broken by the user isn't changed
        QVERIFY(!addons::refreshCopy(u"Thing"_s, u"Thing {\n    settings {\n"_s, widget));
    }

    void everySettingsCopyCompiles_data()
    {
        QTest::addColumn<QString>("copy");
        const QVariantMap manifests = widgets::builtinManifests();
        for (auto widget = manifests.begin(); widget != manifests.end(); ++widget) {
            const QByteArray text = testkit::read(paths::qmlModulesDir()
                                                  + u"/Yasb/Widgets/%1/%1.qml"_s.arg(widget.key()));
            if (const auto copy = addons::settingsCopy(widget.key(), QString::fromUtf8(text)))
                QTest::newRow(qPrintable(widget.key())) << *copy;
        }
    }
    void everySettingsCopyCompiles()
    {
        QFETCH(const QString, copy);
        const testkit::Home home;
        const QString name = QString::fromLatin1(QTest::currentDataTag());
        static QQmlEngine *const engine = [] {
            auto *made = new QQmlEngine(qApp);
            return made;
        }();
        QQmlComponent component(engine, QUrl::fromLocalFile(home.widget(name, copy.toUtf8())));
        QVERIFY2(!component.isError(), qPrintable(component.errorString()));
    }

    void yasbsOwnWidgets()
    {
        const testkit::Home home;
        FakeWeb web;
        addons::Installer installer(web.web(), testkit::stoppedBar());
        const QString source = paths::qmlModulesDir() + u"/Yasb/Widgets/Clock"_s;
        const QString folder = installer.copyBuiltin(u"Clock"_s, std::nullopt);
        QCOMPARE(testkit::read(folder + u"/Clock.qml"_s), testkit::read(source + u"/Clock.qml"_s));
        QCOMPARE(files::in(folder), (QStringList{u"Clock.qml"_s, u"manifest.json"_s}));
        const QString text = QString::fromUtf8(testkit::read(source + u"/Clock.qml"_s));
        installer.copyBuiltin(u"Clock"_s, addons::settingsCopy(u"Clock"_s, text));
        QCOMPARE(files::in(folder), (QStringList{u"Clock.qml"_s, u"manifest.json"_s}));
        QJsonObject manifest = *addons::manifestIn(folder);
        QCOMPARE(installer.newer(folder, manifest).why, u"up to date"_s);
        QVERIFY(widgets::manifestProblem(u"clock"_s).isEmpty());
        manifest[u"version"_s] = 0;
        QVERIFY(installer.newer(folder, manifest).version > 0);
        QVERIFY(installer.update(folder, manifest).version > 0);
        QVERIFY(web.takeAsked().isEmpty());
    }

    void downloadsSayWhatWentWrong()
    {
        // Nothing is listening on this port
        const addons::Web internet = addons::Web::internet();
        QCOMPARE(failureOf([&] { internet.download(u"http://127.0.0.1:9/a"_s); }), u"could not reach the server"_s);
    }
};

YASB_TEST(TestInstaller)
#include "tst_installer.moc"
