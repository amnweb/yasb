#include "support/testing.h"

#include "services/apps/start_apps.h"

#include <winrt/base.h>

// Reads the installed apps of this PC, because there is no fake for them
class TestStartApps : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase() { winrt::init_apartment(winrt::apartment_type::single_threaded); }

    void readsWhatStartLists()
    {
        const StartContent content = readStart();
        const auto isExplorer = [](const StartApp &app) { return app.id == u"Microsoft.Windows.Explorer"; };
        QVERIFY(std::ranges::any_of(content.apps, isExplorer));
        QVERIFY(std::ranges::is_sorted(content.apps, {}, [](const StartApp &app) { return app.name.toCaseFolded(); }));
        QVERIFY(std::ranges::any_of(content.controlPanel, [](const ControlPanelItem &item) {
            return item.canonicalName == u"Microsoft.PowerOptions";
        }));
        for (const ControlPanelItem &item : content.controlPanel)
            QVERIFY2(!item.name.startsWith(u'@'), qPrintable(item.name));
    }

    // Qt treats a shortcut as a link and not as a file
    void readsTheShortcutsInTheStartMenu()
    {
        const QTemporaryDir folder;
        const QString programs = folder.filePath(u"Microsoft/Windows/Start Menu/Programs/Tools"_s);
        const QString target = folder.filePath(u"program.exe"_s);
        testkit::write(target, "x");
        testkit::write(programs + u"/Site.url"_s, "[InternetShortcut]\r\nURL=https://yasb.dev\r\n");
        testkit::write(programs + u"/notes.txt"_s, "x");
        QVERIFY(QFile::link(target, programs + u"/A.B.lnk"_s));
        QVERIFY(QFile::link(folder.path(), programs + u"/Folder.lnk"_s));
        const QByteArray before = qgetenv("APPDATA");
        qputenv("APPDATA", folder.path().toUtf8());
        QStringList names;
        for (const StartShortcut &shortcut : readStart().shortcuts) {
            if (QDir::fromNativeSeparators(shortcut.path).startsWith(folder.path()))
                names.append(shortcut.name);
        }
        qputenv("APPDATA", before);
        names.sort();
        QCOMPARE(names, QStringList({u"A.B"_s, u"Folder"_s, u"Site"_s}));
    }
};

YASB_TEST(TestStartApps)
#include "tst_start_apps.moc"
