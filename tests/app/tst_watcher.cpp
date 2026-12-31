#include "support/testing.h"

#include "app/config_watcher.h"
#include "bar/bar_manager.h"
#include "bar/bar_window.h"
#include "win/events/folder_watch.h"
#include "win/windows.h"

using testkit::expectLog;
using testkit::write;

class TestWatcher : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void reportsFilesInSubfolders()
    {
        const QTemporaryDir folder;
        QDir(folder.path()).mkdir(u"sub"_s);
        QStringList changes;
        const auto watch = win::FolderWatch::create(folder.path(), true, [&](const QString &path) { changes += path; });
        QVERIFY(watch);
        write(folder.filePath(u"a.txt"_s), "1");
        write(folder.filePath(u"sub/b.txt"_s), "1");
        QTRY_VERIFY(changes.contains(folder.filePath(u"a.txt"_s)));
        QTRY_VERIFY(changes.contains(folder.filePath(u"sub/b.txt"_s)));
        // Windows also reports the folder of a changed file, which the watcher has to ignore
        QTest::qWait(50);
        QVERIFY(!changes.contains(folder.filePath(u"sub"_s)));
    }

    void leavesSubfoldersOut()
    {
        const QTemporaryDir folder;
        QDir(folder.path()).mkdir(u"sub"_s);
        QStringList changes;
        const auto watch = win::FolderWatch::create(folder.path(), false,
                                                    [&](const QString &path) { changes += path; });
        write(folder.filePath(u"sub/b.txt"_s), "1");
        write(folder.filePath(u"a.txt"_s), "1");
        QTRY_VERIFY(changes.contains(folder.filePath(u"a.txt"_s)));
        QVERIFY(!changes.contains(folder.filePath(u"sub/b.txt"_s)));
    }

    void reportsEveryFileOfABurst()
    {
        const QTemporaryDir folder;
        QSet<QString> changes, expected;
        const auto watch = win::FolderWatch::create(folder.path(), true, [&](const QString &path) { changes += path; });
        for (int index = 0; index < 100; ++index) {
            const QString path = folder.filePath(u"file %1.qml"_s.arg(index));
            write(path, "x");
            expected += path;
        }
        QTRY_VERIFY(changes.contains(expected));
    }

    void namesTheFolderWhenTooMuchChanged()
    {
        const QTemporaryDir folder;
        QStringList changes;
        const auto watch = win::FolderWatch::create(folder.path(), true, [&](const QString &path) { changes += path; });
        const QString name(150, u'n');
        // No events are processed during the loop, so the buffer of Windows overflows
        for (int index = 0; index < 400; ++index)
            write(folder.filePath(name + QString::number(index)), {});
        QTRY_VERIFY(changes.contains(folder.path()));
    }

    void aMissingFolderIsRefused()
    {
        expectLog(QtWarningMsg, u"Could not watch"_s);
        QVERIFY(!win::FolderWatch::create(u"C:/not/there"_s, true, [](const QString &) {}));
    }

    void aWatchCanBeDeletedByItsOwnChange()
    {
        const QTemporaryDir folder;
        std::unique_ptr<win::FolderWatch> watch;
        bool called = false;
        watch = win::FolderWatch::create(folder.path(), true, [&](const QString &) {
            called = true;
            watch.reset();
        });
        write(folder.filePath(u"a.txt"_s), "1");
        QTRY_VERIFY(called);
        QVERIFY(!watch);
    }

    void closedWatchesLeaveNoHandles()
    {
        const QTemporaryDir folder;
        DWORD before = 0, after = 0;
        for (int round = 0; round < 60; ++round) {
            if (round == 10)
                GetProcessHandleCount(GetCurrentProcess(), &before);
            QVERIFY(win::FolderWatch::create(folder.path(), true, [](const QString &) {}));
        }
        GetProcessHandleCount(GetCurrentProcess(), &after);
        QVERIFY2(after < before + 20, qPrintable(u"%1 handles, then %2"_s.arg(before).arg(after)));
    }

    // Changes of the files update the bars, including a layout outside the config folder
    void theBarsFollowTheirFiles()
    {
        const testkit::Home home;
        QQmlEngine engine;
        engine.addImportPath(paths::qmlDir());
        const auto outside = [&](const QString &folder, const QByteArray &color) {
            const QString path = home.path(folder + u"/top.qml"_s);
            write(path, "import Yasb.Bar\nBar { color: '" + color + "' }\n");
            return path;
        };
        const auto config = [&](const QString &layout, int thickness) {
            home.config(u"config.yaml"_s,
                        u"bars: {a: {layout: '%1', thickness: %2}}"_s.arg(layout).arg(thickness).toUtf8());
        };
        const QString first = outside(u"first"_s, "#ff0000"), second = outside(u"second"_s, "#00ff00");
        config(first, 30);
        BarManager bars(config::load(), &engine);
        bars.createBars();
        const ConfigWatcher watcher(&bars, nullptr);
        const auto color = [&] { return bars.bars().first()->item()->property("color").value<QColor>(); };

        outside(u"first"_s, "#0000ff");
        QTRY_COMPARE(color(), QColor(u"#0000ff"_s));
        config(first, 50);
        QTRY_COMPARE(bars.bars().first()->config().thickness, 50);
        config(second, 50);
        QTRY_COMPARE(color(), QColor(u"#00ff00"_s));
        QCoreApplication::processEvents();
        outside(u"second"_s, "#ffffff");
        QTRY_COMPARE(color(), QColor(u"#ffffff"_s));
        // Saving a file without changes has no effect
        const QQuickItem *item = bars.bars().first()->item();
        outside(u"second"_s, "#ffffff");
        QTest::qWait(400);
        QCOMPARE(bars.bars().first()->item(), item);
    }
};

YASB_TEST(TestWatcher)
#include "tst_watcher.moc"
