#include "support/testing.h"

#include "cli/table.h"

class TestCli : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void commandLinesAreRead()
    {
        const cli::Command &root = cli::root();
        cli::Parsed parsed = cli::parse(root, {u"show-bar"_s, u"-s"_s, u"DELL (1)"_s});
        QCOMPARE(parsed.path, QStringList{u"show-bar"_s});
        QCOMPARE(parsed.value(u"--screen"_s), u"DELL (1)"_s);
        QCOMPARE(cli::parse(root, {u"show-bar"_s, u"--screen=DP1"_s}).value(u"--screen"_s), u"DP1"_s);
        QVERIFY(cli::parse(root, {u"stop"_s, u"-f"_s}).has(u"--force"_s));
        QCOMPARE(cli::parse(root, {u"set-channel"_s, u"dev"_s}).value(u"target_channel"_s), u"dev"_s);
        parsed = cli::parse(root, {u"help"_s, u"addons"_s, u"install"_s});
        QCOMPARE(parsed.values.value(u"command"_s), (QStringList{u"addons"_s, u"install"_s}));
        parsed = cli::parse(root, {u"cloud"_s, u"save"_s, u"latest"_s, u"D:/copies"_s});
        QCOMPARE(parsed.path, (QStringList{u"cloud"_s, u"save"_s}));
        QCOMPARE(parsed.value(u"folder"_s), u"D:/copies"_s);
        QVERIFY(cli::parse(root, {u"set-channel"_s, u"-h"_s}).help);
    }

    void mistakesAreExplained_data()
    {
        QTest::addColumn<QStringList>("arguments");
        QTest::addColumn<QString>("error");
        QTest::newRow("command") << QStringList{u"nope"_s} << u"unrecognized command 'nope'"_s;
        QTest::newRow("option") << QStringList{u"stop"_s, u"--now"_s} << u"unexpected argument '--now'"_s;
        QTest::newRow("argument") << QStringList{u"stop"_s, u"now"_s} << u"unexpected argument 'now'"_s;
        QTest::newRow("value") << QStringList{u"hide-bar"_s, u"-s"_s} << u"a value is required for '-s <SCREEN>'"_s;
        QTest::newRow("flag") << QStringList{u"stop"_s, u"--force=1"_s} << u"'--force' takes no value"_s;
        QTest::newRow("missing") << QStringList{u"set-channel"_s} << u"the argument <TARGET_CHANNEL> is required"_s;
        QTest::newRow("choice") << QStringList{
            u"set-channel"_s,
            u"beta"_s} << u"invalid value 'beta' for <TARGET_CHANNEL> [possible values: stable, preview, dev]"_s;
    }

    void mistakesAreExplained()
    {
        QFETCH(const QStringList, arguments);
        QFETCH(const QString, error);
        QCOMPARE(cli::parse(cli::root(), arguments).error, error);
    }

    void helpIsInPaddedColumns()
    {
        const cli::Command *command = cli::find(cli::root(), {u"set-channel"_s});
        QVERIFY(command);
        QCOMPARE(cli::helpText(*command, u"yasbc set-channel"_s, {}),
                 u"Switch release channels\n"
                 u"\n"
                 u"Usage: yasbc set-channel [OPTIONS] <TARGET_CHANNEL>\n"
                 u"\n"
                 u"Arguments:\n"
                 u"  <TARGET_CHANNEL>  'stable' for tested releases, 'preview' for the latest updates or 'dev' for "
                 u"early test builds [possible values: stable, preview, dev]\n"
                 u"\n"
                 u"Options:\n"
                 u"  -h, --help  Print help\n"_s);
        QCOMPARE(cli::find(cli::root(), {u"nope"_s}), nullptr);
    }

    void errorsShowTheUsage()
    {
        const cli::Command *command = cli::find(cli::root(), {u"set-channel"_s});
        QCOMPARE(cli::errorText(*command, u"yasbc set-channel"_s, u"wrong"_s, {}),
                 u"error: wrong\n\nUsage: yasbc set-channel [OPTIONS] <TARGET_CHANNEL>\n\n"
                 u"For more information, try '--help'.\n"_s);
    }
};

YASB_TEST(TestCli)
#include "tst_cli.moc"
