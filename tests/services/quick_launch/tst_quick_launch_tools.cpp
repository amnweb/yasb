// Tests the calculations and parsers of the providers without a popup

#include "support/testing.h"

#include "services/quick_launch/calculation.h"
#include "services/quick_launch/colors.h"
#include "services/quick_launch/files/disk_search.h"
#include "services/quick_launch/fuzzy.h"
#include "services/quick_launch/result_text.h"
#include "services/quick_launch/ssh_config.h"
#include "services/quick_launch/wsl_distributions.h"
#include "win/system/sqlite.h"

#include <winsqlite/winsqlite3.h>

class TestQuickLaunchTools : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void expressions_data()
    {
        QTest::addColumn<QString>("expression");
        // Empty if it is invalid
        QTest::addColumn<QString>("value");
        const auto add = [](const char *expression, const char *value) {
            QTest::newRow(expression) << QString::fromLatin1(expression) << QString::fromLatin1(value);
        };
        add("6*7", "42");
        add("2^10", "1024");
        add("2**3**2", "512");
        add("-3^2", "-9");
        add("7//2", "3");
        add("-7//2", "-4");
        add("10%3", "1");
        add("15% of 200", "30");
        add("0.1+0.2", "0.3");
        add("9007199254740993+1", "9007199254740994");
        add("0x1F+1", "32");
        add("sqrt(144)", "12");
        add("max(1, 2, 3)", "3");
        add("round(2.5)", "2");
        add("floor(-1.5)", "-2");
        add("(1+2)*3", "9");
        add("1/0", "");
        add("0x", "");
        add("2+", "");
        add("hello", "");
        add("system(1)", "");
    }

    void expressions()
    {
        QFETCH(QString, expression);
        QFETCH(QString, value);
        QCOMPARE(calculate(expression).value_or(QString()), value);
    }

    void anExpressionOfParenthesesEnds() { QVERIFY(!calculate(QString(200'000, u'('))); }

    void betterMatchesScoreHigher()
    {
        const QString code = u"Visual Studio Code"_s;
        QCOMPARE(fuzzyScore(u"vsc"_s, code), 6);
        QCOMPARE(fuzzyScore(u"vs"_s, code), 5);
        QCOMPARE(fuzzyScore(u"visual"_s, code), 4);
        QCOMPARE(fuzzyScore(u"code"_s, code), 3);
        QCOMPARE(fuzzyScore(u"udio"_s, code), 2);
        QCOMPARE(fuzzyScore(u"vlcd"_s, code), 1);
        QVERIFY(!fuzzyScore(u"xyz"_s, code));
        QCOMPARE(splitCamelCase(u"WindowsTerminal"_s), u"Windows Terminal"_s);
    }

    void everyWayToWriteAColour_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("hex");
        const auto add = [](const char *text, const char *hex) {
            QTest::newRow(text) << QString::fromLatin1(text) << QString::fromLatin1(hex);
        };
        add("tomato", "#FF6347");
        add("#f00", "#FF0000");
        add("ff634780", "#FF634780");
        add("rgb(255, 99, 71)", "#FF6347");
        add("255 99 71", "#FF6347");
        add("rgba(255, 99, 71, 0.5)", "#FF634780");
        add("rgba(255, 99, 71, 50%)", "#FF634780");
        add("hsl(9, 100%, 64%)", "#FF6347");
        add("hsla(9, 100%, 64%, 0.5)", "#FF634780");
        add("hsv(9, 72%, 100%)", "#FF6347");
        add("hwb(9 28% 0%)", "#FF6347");
        add("lab(62.21, 57.86, 46.42)", "#FF6347");
        add("lch(62.21, 74.18, 38.74)", "#FF6347");
        add("oklab(0.6962, 0.1652, 0.1045)", "#FF6347");
        add("oklch(0.6962, 0.1955, 32.32)", "#FF6347");
        add("rgb(1, 2, 300)", "");
        add("rgb(1, 2, 3", "");
        add("hsl(400, 1, 1)", "");
        add("colour", "");
    }

    void everyWayToWriteAColour()
    {
        QFETCH(QString, text);
        QFETCH(QString, hex);
        const auto color = colors::parse(text);
        QCOMPARE(color ? colors::hex(*color) : QString(), hex);
    }

    void aColourCanBeReadBackFromEveryFormat()
    {
        const colors::Rgb color{18, 200, 99, 128};
        const auto formats = colors::formats(color);
        QCOMPARE(formats.size(), 9);
        for (const auto &[name, text] : formats) {
            const auto read = colors::parse(text);
            QVERIFY2(read, qPrintable(text));
            QVERIFY2(colors::difference(color, *read) < 1.5, qPrintable(text));
            QVERIFY2(std::abs(read->alpha - 128) <= 1, qPrintable(text));
        }
    }

    void contrastAndMixing()
    {
        const colors::Rgb white{255, 255, 255}, black{}, red{255, 0, 0};
        QCOMPARE(colors::contrast(white, black), 21.0);
        QCOMPARE(colors::contrast(black, white), 21.0);
        const QList<colors::Rgb> mixed{black, {128, 0, 0}, red};
        QCOMPARE(colors::mix(black, red, 3), mixed);
        QCOMPARE(colors::hex(colors::lighter(red, 25)), u"#FF8080"_s);
        QCOMPARE(colors::shades(red).size(), 11);
        QCOMPARE(colors::hex(colors::harmonies(red).first().second), u"#00FFFF"_s);
    }

    void sshHosts()
    {
        const QString config =
            u"# mine\n\nHost *\n    ServerAliveInterval 60\n\nHost web\n\tHostName = 10.0.0.1\n  User root\n"
            "  ProxyJump gate\n\nhost \"db\"\n  port 2222\n  IdentityFile \"C:\\My Keys\\db\"\nMatch user x\n"
            "  Port 1\n"_s;
        const QList<SshHost> hosts{{u"web"_s, u"10.0.0.1"_s, u"root"_s, {}, {}},
                                   {u"db"_s, {}, {}, u"2222"_s, uR"(C:\My Keys\db)"_s}};
        QCOMPARE(parseSshConfig(config), hosts);

        // Only the block of this host is changed, and unknown settings are kept
        const QString changed = replaceSshHost(config, u"web"_s, {u"www"_s, u"10.0.0.2"_s, {}, u"22"_s, {}});
        QCOMPARE(changed,
                 QString(config).replace(u"Host web\n\tHostName = 10.0.0.1\n  User root\n  ProxyJump gate\n"_s,
                                         u"Host www\n    HostName 10.0.0.2\n  ProxyJump gate\n    Port 22\n"_s));

        const QString added = addSshHost(config, {u"new"_s, u"h"_s, {}, {}, u"C:\\a b"_s});
        QVERIFY(added.startsWith(config.trimmed()));
        QCOMPARE(parseSshConfig(added).last(), (SshHost{u"new"_s, u"h"_s, {}, {}, u"C:\\a b"_s}));
        QCOMPARE(addSshHost({}, {u"a"_s, u"b"_s, {}, {}, {}}), u"Host a\n    HostName b\n"_s);
        // Windows line endings are kept
        QCOMPARE(replaceSshHost(u"Host a\r\n  User x\r\n"_s, u"a"_s, {u"a"_s, {}, u"y"_s, {}, {}}),
                 u"Host a\r\n    User y\r\n"_s);
    }

    void wslDistributions()
    {
        // A translated header and a name with a space
        const QString list = u"  NAME            STATUS          VERSION\r\n* Ubuntu          Wird ausgeführt 2\r\n"
                             "  My Debian       Beendet         1\r\n"_s;
        const auto distributions = parseInstalledWsl(list, u"Ubuntu\r\n"_s);
        QCOMPARE(distributions.size(), 2);
        QCOMPARE(distributions[0].name, u"Ubuntu"_s);
        QVERIFY(distributions[0].isDefault && distributions[0].isRunning);
        QCOMPARE(distributions[1].name, u"My Debian"_s);
        QCOMPARE(distributions[1].version, u"1"_s);
        QVERIFY(!distributions[1].isDefault && !distributions[1].isRunning);

        const auto online = parseOnlineWsl(
            u"The following is a list of valid distributions that can be installed.\r\n"
            "Install using 'wsl.exe --install <Distro>'.\r\n\r\n"
            "NAME            FRIENDLY NAME\r\nUbuntu-24.04    Ubuntu 24.04 LTS\r\narch  Arch\r\n"_s);
        QCOMPARE(online.size(), 2);
        QCOMPARE(online[0], std::pair(u"Ubuntu-24.04"_s, u"Ubuntu 24.04 LTS"_s));

        const QString text = u"Ubuntu läuft"_s;
        QCOMPARE(wslText(QByteArray(reinterpret_cast<const char *>(text.utf16()), text.size() * 2)), text);
        QCOMPARE(wslText(text.toUtf8()), text);
    }

    void numbersAndTimes()
    {
        QCOMPARE(grouped(1234567.891, 2), u"1,234,567.89"_s);
        QCOMPARE(withoutZeros(u"2.500"_s), u"2.5"_s);
        QCOMPARE(withoutZeros(u"2.000"_s), u"2"_s);
        QCOMPARE(withoutZeros(u"200"_s), u"200"_s);
        QCOMPARE(sizeText(0), u"0 B"_s);
        QCOMPARE(sizeText(1536), u"1.5 KB"_s);
        QCOMPARE(sizeText(qint64(5) << 40), u"5.0 TB"_s);
        const QDateTime now = QDateTime::currentDateTimeUtc();
        QCOMPARE(timeAgo(now), u"just now"_s);
        QCOMPARE(timeAgo(now.addSecs(-3700)), u"1h ago"_s);
        QCOMPARE(timeAgo(now.addDays(-1)), u"1 day ago"_s);
        QCOMPARE(timeAgo(QDateTime(QDate(2020, 2, 3), QTime(12, 0), QTimeZone::UTC)), u"Feb 03, 2020"_s);
        QCOMPARE(splitCommand(u"  Hash  Hello World "_s), std::pair(u"hash"_s, u"Hello World"_s));
        QCOMPARE(splitCommand({}), std::pair(QString(), QString()));
    }

    void filesOnTheDisk()
    {
        const QTemporaryDir folder;
        for (const QString &name :
             {u"a/Report one.txt"_s, u"a/b/report two.TXT"_s, u"node_modules/report.txt"_s, u"c/report/x.md"_s})
            QVERIFY(testkit::write(folder.filePath(name), "12345"));
        const auto find = [&](const QString &query, int most = 10) {
            QStringList names;
            for (const FoundFile &file :
                 searchDisk(QDir::toNativeSeparators(folder.path()) + u"\\ "_s + query, most, {}))
                names.append(file.path.sliced(folder.path().size() + 1) + (file.isFolder ? u'/' : u':')
                             + QString::number(file.size));
            names.sort(Qt::CaseInsensitive);
            return names;
        };
        QCOMPARE(find(u"report"_s),
                 (QStringList{uR"(a\b\report two.TXT:5)"_s, uR"(a\Report one.txt:5)"_s, uR"(c\report/0)"_s}));
        QCOMPARE(find(u"*.txt"_s), (QStringList{uR"(a\b\report two.TXT:5)"_s, uR"(a\Report one.txt:5)"_s}));
        QCOMPARE(find(u"?.md"_s), QStringList{uR"(c\report\x.md:5)"_s});
        // Files in higher folders come first
        QCOMPARE(find(u"*.txt"_s, 1), QStringList{uR"(a\Report one.txt:5)"_s});
        Cancelled cancelled;
        cancelled.cancel();
        QVERIFY(searchDisk(u"e"_s, 10, cancelled).isEmpty());
    }

    void databases()
    {
        const QTemporaryDir folder;
        const QString path = folder.filePath(u"ä b.sqlite"_s);
        sqlite3 *database = nullptr;
        QCOMPARE(sqlite3_open(path.toUtf8().constData(), &database), SQLITE_OK);
        QCOMPARE(
            sqlite3_exec(database,
                         "PRAGMA journal_mode=WAL; CREATE TABLE t (a, b); INSERT INTO t VALUES ('ü', 1), (NULL, 2.5);",
                         nullptr, nullptr, nullptr),
            SQLITE_OK);
        // The other program still has the database open
        const QList<QStringList> rows{{u"ü"_s, u"1"_s}, {QString(), u"2.5"_s}};
        QCOMPARE(win::querySqlite(path, u"SELECT a, b FROM t"_s), rows);
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, win::querySqlite(path, u"DELETE FROM t"_s));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, win::querySqlite(path, u"SELECT nothing FROM t"_s));
        sqlite3_close(database);
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,
                                 win::querySqlite(folder.filePath(u"none.sqlite"_s), u"SELECT 1"_s));
        QVERIFY(!QFileInfo::exists(folder.filePath(u"none.sqlite"_s)));
    }
};

YASB_TEST(TestQuickLaunchTools)
#include "tst_quick_launch_tools.moc"
