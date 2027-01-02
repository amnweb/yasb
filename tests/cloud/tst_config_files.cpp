#include "support/testing.h"

#include "cloud/config_files.h"

#include <QProcess>

using testkit::Home;

namespace {

const QStringList CONFIG{u"assets/icon.png"_s, u"config.yaml"_s, u"themes/yasb.qml"_s};

QStringList kept(const QStringList &rules = {})
{
    QStringList names;
    for (const cloud::ConfigFile &file : cloud::configFiles(rules))
        names.append(file.name);
    return names;
}

} // namespace

class TestConfigFiles : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void whatIsNeverInABackup()
    {
        const Home home = with({u"yasb.log"_s, u"logs/yasb.log.1"_s, u"a.TMP"_s, u"b.bak"_s, u"~$c.docx"_s,
                                u".git/HEAD"_s, u"dumps/yasb.dmp"_s, u"widgets/node_modules/a.js"_s});
        QCOMPARE(kept(), CONFIG);
        const auto files = cloud::configFiles({});
        QCOMPARE(files[1].size, 11);
        QCOMPARE(cloud::sizeOf(files), 41);
        // In nanoseconds
        const QDateTime changed = QFileInfo(files[1].path).lastModified();
        QCOMPARE(files[1].changed / 1000000, changed.toMSecsSinceEpoch());
    }

    void linksAreNotFollowed()
    {
        const Home home = with({});
        const QTemporaryDir other;
        QVERIFY(testkit::write(other.filePath(u"secret.txt"_s), "x"));
        QCOMPARE(QProcess::execute(u"cmd.exe"_s, {u"/q"_s, u"/c"_s, u"mklink"_s, u"/j"_s,
                                                  QDir::toNativeSeparators(paths::configDir() + u"/link"_s),
                                                  QDir::toNativeSeparators(other.path())}),
                 0);
        QCOMPARE(kept(), CONFIG);
    }

    void rules_data()
    {
        QTest::addColumn<QString>("rule");
        QTest::addColumn<QStringList>("left");
        QTest::newRow("name in any folder") << u"*.env"_s << QStringList{u".env"_s, u"scripts/Deploy.ENV"_s};
        QTest::newRow("case") << u"DEPLOY.env"_s << QStringList{u"scripts/Deploy.ENV"_s};
        QTest::newRow("folder") << u"secrets/*"_s << QStringList{u"secrets/a/keys.txt"_s, u"secrets/keys.txt"_s};
        QTest::newRow("path") << u"secrets/keys.txt"_s << QStringList{u"secrets/keys.txt"_s};
        QTest::newRow("only the name") << u"secrets"_s << QStringList();
        QTest::newRow("name") << u"keys.txt"_s
                              << QStringList{u"notes/keys.txt"_s, u"secrets/a/keys.txt"_s, u"secrets/keys.txt"_s};
        QTest::newRow("one character") << u"a?c.txt"_s << QStringList{u"notes/a[c.txt"_s, u"notes/abc.txt"_s};
        QTest::newRow("one of these") << u"a[xb]c.txt"_s << QStringList{u"notes/abc.txt"_s};
        QTest::newRow("none of these") << u"a[!b]c.txt"_s << QStringList{u"notes/a[c.txt"_s};
        QTest::newRow("no closing bracket") << u"a[c.txt"_s << QStringList{u"notes/a[c.txt"_s};
        QTest::newRow("no pattern of another kind") << u"(.|a)+"_s << QStringList();
        // YASB can't start without this file, but a file in a subfolder can be excluded
        QTest::newRow("config") << u"*.yaml"_s << QStringList{u"notes/config.yaml"_s};
        QTest::newRow("config by name") << u"config.yaml"_s << QStringList{u"notes/config.yaml"_s};
    }

    void rules()
    {
        QFETCH(const QString, rule);
        QFETCH(const QStringList, left);
        const Home home = with({u".env"_s, u"scripts/Deploy.ENV"_s, u"secrets/keys.txt"_s, u"secrets/a/keys.txt"_s,
                                u"notes/keys.txt"_s, u"notes/abc.txt"_s, u"notes/a[c.txt"_s, u"notes/config.yaml"_s});
        const QStringList all = kept();
        QCOMPARE(all.size(), CONFIG.size() + 8);
        QStringList expected = all;
        for (const QString &name : left)
            QCOMPARE(expected.removeAll(name), 1);
        QCOMPARE(kept({rule}), expected);
    }

    void withoutAConfig()
    {
        const Home home;
        QDir().rmdir(paths::configDir());
        QVERIFY(testkit::failureOf([] { cloud::configFiles({}); }).contains(u"There is no config folder"_s));
    }

private:
    static Home with(const QStringList &names)
    {
        Home home;
        for (const QString &name : CONFIG + names)
            home.config(name, name.toUtf8());
        return home;
    }
};

YASB_TEST(TestConfigFiles)
#include "tst_config_files.moc"
