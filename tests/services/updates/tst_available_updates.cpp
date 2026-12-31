#include "bar/bar_manager.h"
#include "bar/bar_window.h"
#include "services/updates/available_updates.h"
#include "services/updates/scoop.h"
#include "services/updates/skipped_versions.h"
#include "services/updates/update_terminal.h"
#include "support/testing.h"

#include <QSemaphore>

#include <mutex>

namespace {

// Replaces Windows Update, winget and Scoop, so that the tests never run them. Every check keeps this object alive,
// because it can still be running after its test has finished.
struct Tools : std::enable_shared_from_this<Tools>
{
    // Protects all members below, because the tools use their own threads
    std::mutex mutex;
    QMap<QString, updates::Found> found{
        {u"windows"_s,
         {.updates = {{.id = u"u1"_s,
                       .name = u"Cumulative Update"_s,
                       .details = {{u"category"_s, u"Security Updates"_s},
                                   {u"kb"_s, u"KB5049981"_s},
                                   {u"severity"_s, u"Important"_s},
                                   {u"downloaded"_s, true}}}},
          .restartRequired = true}},
        {u"winget"_s,
         {.updates = {{u"Git.Git"_s, u"Git"_s, u"2.47.0"_s, u"2.47.1"_s},
                      {u"Microsoft.Edge"_s, u"Microsoft Edge"_s, u"130"_s, u"131"_s}}}},
        {u"scoop"_s, {.updates = {{u"ffmpeg"_s, u"ffmpeg"_s, u"7.1"_s, u"7.1.1"_s}}}},
    };
    QMap<QString, QString> errors;
    QStringList checks;
    QStringList installs;
    // Every release lets one install finish
    QSemaphore terminals;
    std::optional<QString> slow;
    QSemaphore answers;

    void use()
    {
        const auto tool = [this](const QString &id, const QString &name) {
            updates::Tool made{id, name, std::chrono::milliseconds(0), [this, self = shared_from_this(), id] {
                                   std::unique_lock lock(mutex);
                                   checks.append(id);
                                   const updates::Found result = found[id];
                                   const QString error = errors.value(id);
                                   if (slow == id) {
                                       lock.unlock();
                                       answers.acquire();
                                   }
                                   if (!error.isEmpty())
                                       throw background::Failure{error};
                                   return result;
                               }};
            if (id != "windows"_L1) {
                made.install = [this, self = shared_from_this(), id](const QStringList &ids) {
                    {
                        const std::scoped_lock lock(mutex);
                        installs.append(id + u": "_s + ids.join(u' '));
                    }
                    terminals.acquire();
                };
            }
            return made;
        };
        updates::setTools(
            {tool(u"windows"_s, u"Windows Update"_s), tool(u"winget"_s, u"Winget"_s), tool(u"scoop"_s, u"Scoop"_s)});
    }

    template<typename Change>
    auto locked(Change change)
    {
        const std::scoped_lock lock(mutex);
        return change();
    }
    int checksOf(const QString &id)
    {
        return locked([&] { return int(checks.count(id)); });
    }
};

QStringList shown(const AvailableUpdates &updates)
{
    QStringList ids;
    for (const QVariant &update : updates.updates())
        ids.append(update.toMap()[u"source"_s].toString() + u':' + update.toMap()[u"id"_s].toString());
    return ids;
}

QVariantMap sourceOf(const AvailableUpdates &updates, const QString &id)
{
    for (const QVariant &source : updates.sources()) {
        if (source.toMap()[u"id"_s] == id)
            return source.toMap();
    }
    return {};
}

} // namespace

class TestAvailableUpdates : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        QDir(paths::appData({})).removeRecursively();
        SkippedVersions::instance().load();
        m_tools = std::make_shared<Tools>();
        m_tools->use();
    }
    void cleanup()
    {
        // The sources are destroyed together with their last user
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QTest::qWait(20);
    }

    void everySourceIsCheckedAndShown()
    {
        AvailableUpdates updates;
        QTRY_COMPARE(updates.count(), 4);
        QCOMPARE(shown(updates),
                 (QStringList{u"windows:u1"_s, u"winget:Git.Git"_s, u"winget:Microsoft.Edge"_s, u"scoop:ffmpeg"_s}));
        QVERIFY(updates.restartRequired());
        QVERIFY(updates.checked().isValid());
        QVERIFY(!updates.checking());
        QCOMPARE(updates.updates().first().toMap()[u"kb"_s], u"KB5049981"_s);
        QCOMPARE(sourceOf(updates, u"winget"_s)[u"count"_s], 2);
        QCOMPARE(sourceOf(updates, u"windows"_s)[u"name"_s], u"Windows Update"_s);
    }

    void widgetsShareTheChecks()
    {
        AvailableUpdates first, second, slower;
        slower.setPackageInterval(7'200'000);
        QTRY_COMPARE(first.count() + second.count() + slower.count(), 12);
        QCOMPARE(m_tools->checksOf(u"winget"_s), 2);
        QCOMPARE(m_tools->checksOf(u"windows"_s), 1);
        // The minimum is 10 minutes, and 30 minutes for Windows
        first.setPackageInterval(1);
        first.setWindowsInterval(1);
        QCOMPARE(first.property("packageInterval"), 600'000);
        QCOMPARE(first.property("windowsInterval"), 1'800'000);
    }

    void aToolThatIsNotThere()
    {
        m_tools->found[u"scoop"_s] = {.installed = false};
        AvailableUpdates updates;
        QTRY_COMPARE(updates.count(), 3);
        QTRY_COMPARE(sourceOf(updates, u"scoop"_s)[u"installed"_s], false);
    }

    void aSourceTurnedOffIsLeftOut()
    {
        AvailableUpdates updates;
        updates.setWindowsUpdate(false);
        QTRY_COMPARE(updates.count(), 3);
        QCOMPARE(m_tools->checksOf(u"windows"_s), 0);
        QVERIFY(!updates.restartRequired());
        updates.setWinget(false);
        QTRY_COMPARE(updates.count(), 1);
    }

    void excludedUpdatesAreLeftOut()
    {
        AvailableUpdates updates;
        updates.setExclude({u"microsoft.edge"_s, u"Cumulative"_s, u" "_s});
        QTRY_COMPARE(updates.count(), 2);
        QCOMPARE(shown(updates), (QStringList{u"winget:Git.Git"_s, u"scoop:ffmpeg"_s}));
        updates.setExclude({});
        QCOMPARE(updates.count(), 4);
    }

    void aSkippedVersionHidesUntilANewerOne()
    {
        AvailableUpdates updates, other;
        QTRY_COMPARE(updates.count(), 4);
        updates.skip(u"winget"_s, u"Git.Git"_s);
        QCOMPARE(updates.count(), 3);
        QCOMPARE(other.count(), 3);
        const QVariantList skipped{QVariantMap{
            {u"source"_s, u"winget"_s}, {u"id"_s, u"Git.Git"_s}, {u"name"_s, u"Git"_s}, {u"version"_s, u"2.47.1"_s}}};
        QCOMPARE(updates.skipped(), skipped);
        // The skipped version is still known after a restart
        SkippedVersions::instance().load();
        QVERIFY(SkippedVersions::instance().contains(u"winget"_s, {u"Git.Git"_s, {}, {}, u"2.47.1"_s}));
        m_tools->locked([&] { m_tools->found[u"winget"_s].updates[0].availableVersion = u"2.48.0"_s; });
        updates.check(u"winget"_s);
        QTRY_COMPARE(updates.count(), 4);
        updates.restore(u"winget"_s, u"Git.Git"_s);
        QCOMPARE(updates.skipped(), QVariantList());
    }

    void aFailedCheckKeepsWhatWasFound()
    {
        AvailableUpdates updates;
        QTRY_COMPARE(updates.count(), 4);
        m_tools->locked([&] { m_tools->errors[u"winget"_s] = u"Could not run winget."_s; });
        updates.check(u"winget"_s);
        QTRY_COMPARE(sourceOf(updates, u"winget"_s)[u"error"_s], u"Could not run winget."_s);
        QCOMPARE(updates.count(), 4);
        m_tools->locked([&] { m_tools->errors.clear(); });
        updates.check({});
        QTRY_COMPARE(sourceOf(updates, u"winget"_s)[u"error"_s], QString());
    }

    void installingChecksAgainOnceTheTerminalCloses()
    {
        AvailableUpdates updates;
        QTRY_COMPARE(updates.count(), 4);
        m_tools->locked([&] { m_tools->found[u"winget"_s].updates.clear(); });
        const QStringList both{u"Git.Git"_s, u"Microsoft.Edge"_s};
        updates.install(u"winget"_s, both);
        updates.install(u"winget"_s, both);
        QCOMPARE(sourceOf(updates, u"winget"_s)[u"installing"_s], true);
        QTRY_COMPARE(m_tools->locked([&] { return m_tools->installs; }),
                     QStringList{u"winget: Git.Git Microsoft.Edge"_s});
        // A check is ignored during an install
        updates.check(u"winget"_s);
        QCOMPARE(m_tools->checksOf(u"winget"_s), 1);
        m_tools->terminals.release();
        QTRY_COMPARE(updates.count(), 2);
        QCOMPARE(m_tools->checksOf(u"winget"_s), 2);
        QCOMPARE(sourceOf(updates, u"winget"_s)[u"installing"_s], false);
    }

    void aCheckFromBeforeTheInstallIsDoneAgain()
    {
        AvailableUpdates updates;
        QTRY_COMPARE(updates.count(), 4);
        m_tools->locked([&] { m_tools->slow = u"winget"_s; });
        updates.check(u"winget"_s);
        QTRY_COMPARE(m_tools->checksOf(u"winget"_s), 2);
        updates.install(u"winget"_s, {u"Git.Git"_s});
        m_tools->locked([&] {
            m_tools->found[u"winget"_s].updates.clear();
            m_tools->slow.reset();
        });
        m_tools->terminals.release();
        QTRY_COMPARE(sourceOf(updates, u"winget"_s)[u"installing"_s], false);
        QCOMPARE(updates.count(), 4);
        m_tools->answers.release();
        QTRY_COMPARE(updates.count(), 2);
        QCOMPARE(m_tools->checksOf(u"winget"_s), 3);
    }

    void scoopsAnswer()
    {
        const QByteArray json = R"([
            {"Name": "ffmpeg", "Installed Version": "7.1", "Latest Version": "7.1.1", "Info": ""},
            {"Name": "git", "Installed Version": "2.47.0", "Latest Version": "2.47.1", "Info": "Held package"},
            {"Name": "nodejs", "Installed Version": "20.1.0", "Latest Version": "", "Info": "Manifest removed"}])";
        const QList<updates::Update> found = scoop::updatesIn(json);
        QCOMPARE(found.size(), 1);
        QCOMPARE(found[0].id, u"ffmpeg"_s);
        QCOMPARE(found[0].installedVersion, u"7.1"_s);
        QCOMPARE(found[0].availableVersion, u"7.1.1"_s);
        QCOMPARE(scoop::updatesIn("[]").size(), 0);
    }

    void scoopIsFoundInItsFolder()
    {
        const QByteArray path = qgetenv("PATH"), folder = qgetenv("SCOOP");
        qputenv("PATH", "");
        qputenv("SCOOP", m_home.path(u"scoop"_s).toUtf8());
        QCOMPARE(scoop::program(), QString());
        const QString program = m_home.path(u"scoop/shims/scoop"_s);
        testkit::write(program + u".cmd"_s, "");
        testkit::write(program + u".ps1"_s, "");
        QCOMPARE(scoop::program(), QDir::toNativeSeparators(program + u".ps1"_s));
        qputenv("PATH", path);
        folder.isNull() ? qunsetenv("SCOOP") : qputenv("SCOOP", folder);
    }

    // Replaces Scoop with a script that logs its calls
    void scoopDownloadsItsListsOnce()
    {
        const QByteArray path = qgetenv("PATH"), folder = qgetenv("SCOOP");
        const auto restore = qScopeGuard([&] {
            qputenv("PATH", path);
            folder.isNull() ? qunsetenv("SCOOP") : qputenv("SCOOP", folder);
        });
        qputenv("PATH", qgetenv("SystemRoot") + "\\System32\\WindowsPowerShell\\v1.0");
        qputenv("SCOOP", m_home.path(u"fake"_s).toUtf8());
        const QString program = m_home.path(u"fake/shims/scoop"_s);
        testkit::write(program + u".cmd"_s, "");
        testkit::write(program + u".ps1"_s, "Add-Content \"$PSScriptRoot\\calls.txt\" \"$args\"\n"
                                            "Write-Host 'Scoop is up to date.'\n"
                                            "if ($args[0] -eq 'status') {\n"
                                            "    [pscustomobject]@{Name = 'jq'; 'Installed Version' = '1.7';"
                                            " 'Latest Version' = '1.8'; Info = ''}\n"
                                            "}\n");
        const updates::Found found = scoop::check();
        QCOMPARE(found.updates.size(), 1);
        QCOMPARE(found.updates[0].id, u"jq"_s);
        QFile calls(m_home.path(u"fake/shims/calls.txt"_s));
        QVERIFY(calls.open(QIODevice::ReadOnly | QIODevice::Text));
        // Without the option, status would download them again
        QCOMPARE(calls.readAll(), "update\nstatus --local\n");
    }

    // Uses the real PowerShell
    void namesInACommandAreQuoted()
    {
        const QString name = u"it's; \u2018a\u2019 $(1+1) \"b\" `n é"_s;
        QCOMPARE(terminal::quoted(u"it's"_s), u"'it''s'"_s);
        QCOMPARE(
            QString::fromUtf8(terminal::output(u"Write-Output "_s + terminal::quoted(name), std::chrono::seconds(30))),
            name);
    }

    void thePopupListsEachSource_data()
    {
        QTest::addColumn<bool>("isUpToDate");
        QTest::newRow("updates") << false;
        QTest::newRow("up to date") << true;
    }
    void thePopupListsEachSource()
    {
        QFETCH(const bool, isUpToDate);
        testkit::failOnWarnings();
        if (isUpToDate) {
            for (updates::Found &found : m_tools->found)
                found = {};
        }
        QQmlEngine engine;
        engine.addImportPath(paths::qmlDir());
        addImageProviders(&engine);
        const QByteArray yaml = "bars: {a: {length: 100%, widgets: {center: [Updates]}}}";
        BarManager manager(config::validate(YamlValue::parse(yaml)), &engine);
        manager.createBars();
        QQuickItem *widget = nullptr;
        QTRY_VERIFY((widget = testkit::findWidget(manager.bars().first()->contentItem(), u"Updates"_s)) != nullptr);
        auto *updates = widget->findChild<AvailableUpdates *>();
        QVERIFY(updates != nullptr);
        QTRY_VERIFY(updates->checked().isValid() && !updates->checking());
        QTRY_COMPARE(updates->count(), isUpToDate ? 0 : 4);
        // The widget is only visible if there are updates
        QTRY_COMPARE(widget->isVisible(), !isUpToDate);
        QVERIFY(QMetaObject::invokeMethod(widget, "togglePopup"));
        const auto isShown = [](const QString &name) {
            for (const QWindow *window : QGuiApplication::topLevelWindows()) {
                const auto *quick = qobject_cast<const QQuickWindow *>(window);
                const QQuickItem *item = quick != nullptr && window->isVisible()
                                             ? testkit::named(quick->contentItem(), name)
                                             : nullptr;
                if (item != nullptr)
                    return item->isVisible();
            }
            return false;
        };
        QTRY_VERIFY(isShown(isUpToDate ? u"upToDate"_s : u"sources"_s));
        QCOMPARE(isShown(u"upToDate"_s), isUpToDate);
        QCOMPARE(isShown(u"restart"_s), !isUpToDate);
        QTest::qWait(50);
    }

private:
    testkit::Home m_home;
    std::shared_ptr<Tools> m_tools;
};

YASB_TEST(TestAvailableUpdates)
#include "tst_available_updates.moc"
