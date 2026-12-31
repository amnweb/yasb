#include "addons/addon_settings.h"
#include "cli/addons.h"
#include "config/widget_files.h"
#include "core/files.h"
#include "fake_web.h"

using testkit::FakeWeb;

namespace {

// Runs yasbc addons with a command line
struct Typed
{
    const testkit::Home home;
    FakeWeb web;
    QString answer = u"n"_s;
    QStringList questions;
    int code = 0;

    Typed() { addons::Settings{.noticeSeen = true}.save(); }

    // Returns the output
    QString run(const QString &command, bool colored = false)
    {
        const cli::Parsed parsed = cli::parse(cli::root(), u"addons "_s.append(command).split(u' '));
        if (!parsed.error.isEmpty())
            return parsed.error;
        QString text;
        addons::Installer installer(web.web(), testkit::stoppedBar());
        code = cli::runAddons(parsed, installer,
                              {[&](const QString &line) { text += line + u'\n'; },
                               [&](const QString &question) {
                                   questions.append(question);
                                   return answer;
                               },
                               colored});
        return text;
    }
    // Returns the cells of a table row
    QStringList cells(const QString &command, qsizetype line)
    {
        return run(command).split(u'\n').value(line).split(u' ', Qt::SkipEmptyParts);
    }
    QByteArray note() const { return testkit::read(paths::widgetsDir() + u"/someone.note/Note.qml"_s); }
};

const QString DISABLED = u"disabled in yasb-addons"_s;

} // namespace

class TestAddonsCli : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void theCommandLine()
    {
        const cli::Parsed parsed = cli::parse(
            cli::root(), {u"addons"_s, u"install"_s, u"a.b"_s, u"--version"_s, u"3"_s, u"--force"_s});
        QCOMPARE(parsed.path, (QStringList{u"addons"_s, u"install"_s}));
        QCOMPARE(parsed.value(u"id"_s), u"a.b"_s);
        QCOMPARE(parsed.value(u"--version"_s), u"3"_s);
        QVERIFY(!cli::parse(cli::root(), {u"addons"_s, u"install"_s}).error.isEmpty());
        QVERIFY(cli::parse(cli::root(), {u"addons"_s, u"update"_s}).error.isEmpty());
        Typed typed;
        QCOMPARE(typed.run(u"install a.b --version x"_s), u"--version needs a whole number, not 'x'.\n"_s);
        typed.run(u"install clock --version 1"_s);
        QCOMPARE(typed.code, 1);
        typed.run(u"install someone.note --full"_s);
        QCOMPARE(typed.code, 1);
    }

    void installAndUpdate()
    {
        Typed typed;
        typed.web.publish(u"someone.note"_s, u"widget"_s, {1, 2});
        QString text = typed.run(u"install Someone.Note"_s);
        QVERIFY(text.startsWith(u"Installed note v2 to "_s));
        QVERIFY(text.endsWith(u"Add someone.note to a bar's widgets in config.yaml to use it.\n"_s));
        QCOMPARE(typed.note(), "// v2\n");
        QVERIFY(typed.run(u"install someone.note"_s).contains(u"already exists. Use update, or --force"_s));
        QCOMPARE(typed.run(u"install someone.note --version 3 --force"_s),
                 u"Could not install someone.note: no v3, versions: 1, 2\n"_s);
        typed.run(u"install someone.note --version 1 --force"_s);
        QCOMPARE(typed.note(), "// v1\n");

        // The updates are listed before anything is changed
        text = typed.run(u"update"_s);
        QVERIFY(text.endsWith(u"\n1 update available.\nRun 'yasbc addons update <id>' for one, or 'yasbc addons update "
                              "--all' for all.\n"_s));
        QCOMPARE(typed.cells(u"update"_s, 2),
                 (QStringList{u"someone.note"_s, u"someone.note"_s, u"widget"_s, u"1"_s, u"2"_s, u"yasb-addons"_s}));
        QCOMPARE(typed.note(), "// v1\n");
        QCOMPARE(typed.run(u"update --all"_s), u"someone.note: updated to v2\n"_s);
        QCOMPARE(typed.run(u"update"_s), u"Everything is up to date.\n"_s);
        QCOMPARE(typed.run(u"update someone.note"_s), u"someone.note: up to date\n"_s);
        QVERIFY(typed.run(u"update someone.lamp"_s).startsWith(u"No widget, theme, layout or config named"_s));
        QCOMPARE(typed.run(u"update someone.note --all"_s), u"Name a widget or use --all, not both.\n"_s);
        QVERIFY(typed.questions.isEmpty());
    }

    void anUpdateAsksBeforeItReplacesTheUsersChanges()
    {
        Typed typed;
        typed.web.publish(u"someone.note"_s, u"widget"_s, {1});
        typed.run(u"install someone.note"_s);
        typed.home.widget(u"someone.note"_s, "// mine\n");
        typed.web.publish(u"someone.note"_s, u"widget"_s, {1, 2});
        QVERIFY(typed.run(u"update --all"_s).startsWith(u"You changed files in someone.note."_s));
        QCOMPARE(typed.questions, QStringList{u"Do you want to update it? [y/N] "_s});
        QCOMPARE(typed.note(), "// mine\n");
        typed.answer = u"y"_s;
        typed.run(u"update someone.note"_s);
        QCOMPARE(typed.note(), "// v2\n");
    }

    void theStatisticsNoticeIsPrintedOnce()
    {
        Typed typed;
        QVERIFY(addons::Settings().save());
        typed.web.publish(u"someone.note"_s, u"widget"_s, {1, 2});
        QVERIFY(
            typed.run(u"install someone.note --version 1"_s).startsWith(u"Install statistics: YASB sends anonymous"_s));
        QVERIFY(addons::Settings::load().noticeSeen);
        QCOMPARE(typed.run(u"update someone.note"_s), u"someone.note: updated to v2\n"_s);
    }

    void disabledVersions()
    {
        Typed typed;
        typed.web.publish(u"someone.note"_s, u"widget"_s, {1, 2});
        typed.run(u"install someone.note"_s);
        typed.web.change(u"disabled"_s, u"Loses notes"_s, 2);
        QCOMPARE(typed.run(u"install someone.note --version 2 --force"_s),
                 u"Could not install someone.note: v2 is %1: Loses notes\n"_s.arg(DISABLED));
        QCOMPARE(typed.cells(u"search someone"_s, 2).value(3), u"1"_s);
        // It doesn't downgrade to v1
        QCOMPARE(typed.run(u"update --all"_s), u"someone.note: v2 is %1: Loses notes\n"_s.arg(DISABLED));
        QCOMPARE(typed.note(), "// v2\n");
        QCOMPARE(typed.run(u"show someone.note --versions"_s), u"Found note [someone.note]\nVersion\n-------\n1\n"_s);
        typed.web.publish(u"someone.note"_s, u"widget"_s, {1, 2, 3});
        typed.web.change(u"disabled"_s, u"Loses notes"_s, 2);
        QCOMPARE(typed.run(u"update someone.note"_s), u"someone.note: updated to v3\n"_s);

        typed.web.change(u"disabled"_s, u"Breaks the bar"_s);
        QCOMPARE(typed.run(u"install someone.note --force"_s),
                 u"Could not install someone.note: %1: Breaks the bar\n"_s.arg(DISABLED));
        QCOMPARE(typed.run(u"search someone"_s), u"No widgets or addons match 'someone'.\n"_s);
        QCOMPARE(typed.run(u"update --all"_s), u"someone.note: %1: Breaks the bar\n"_s.arg(DISABLED));
        QVERIFY(typed.run(u"show someone.note"_s).endsWith(u"Installed: 3\nDisabled: Breaks the bar\n"_s));

        typed.web.putIndex({{u"disabled"_s, u"Back soon"_s}});
        const QString reason = u"every addon is %1 for now: Back soon\n"_s.arg(DISABLED);
        QCOMPARE(typed.run(u"install someone.clock"_s), u"Could not install someone.clock: "_s + reason);
        QCOMPARE(typed.run(u"search someone"_s), u"Could not search yasb-addons: "_s + reason);
        QCOMPARE(typed.run(u"update --all"_s), u"someone.note: could not check for an update: "_s + reason);
        QCOMPARE(typed.code, 1);
        QCOMPARE(typed.note(), "// v3\n");
    }

    void knownProblems()
    {
        Typed typed;
        typed.web.publish(u"someone.note"_s, u"widget"_s, {1, 2});
        typed.web.change(u"issue"_s, 88, 2);
        const QString issue = u"https://github.com/amnweb/yasb-addons/issues/88\n"_s;
        QVERIFY(typed.run(u"show someone.note"_s).contains(u"Known Problems: "_s + issue));
        QVERIFY(
            typed.run(u"install someone.note"_s)
                .startsWith(u"note v2 has known problems. Some parts may not work with the newest YASB: "_s + issue));
        QVERIFY(!typed.run(u"install someone.note --version 1 --force"_s).contains(u"known problems"_s));
    }

    void searchAndShow()
    {
        Typed typed;
        typed.web.publish(u"someone.note"_s, u"widget"_s, {1, 2});
        QCOMPARE(typed.run(u"search nothing"_s), u"No widgets or addons match 'nothing'.\n"_s);
        QCOMPARE(typed.cells(u"search SOMEONE"_s, 2),
                 (QStringList{u"note"_s, u"someone.note"_s, u"widget"_s, u"2"_s, u"yasb-addons"_s}));
        QCOMPARE(typed.cells(u"search clock"_s, 0),
                 (QStringList{u"Name"_s, u"Id"_s, u"Type"_s, u"Version"_s, u"Source"_s}));

        typed.web.put(testkit::RAW + u"widgets/someone/note/2/changes.txt"_s, "Keeps notes.\n\nFaster.\n");
        typed.web.change(u"homepage"_s, u"https://example.com/note"_s);
        typed.web.change(u"releaseNotesUrl"_s, u"https://example.com/note/v2"_s, 2);
        QCOMPARE(typed.run(u"show Someone.Note"_s),
                 u"Found note [someone.note]\nVersion: 2\nAuthor: someone\nType: widget\nDescription: A widget\n"
                 "Homepage: https://example.com/note\n"
                 "Source Url: https://github.com/amnweb/yasb-addons/tree/main/widgets/someone/note\n"
                 "Released: 2026-01-02\nRelease Notes:\n  Keeps notes.\n\n  Faster.\n"
                 "Release Notes Url: https://example.com/note/v2\n"_s);
        QCOMPARE(typed.run(u"show someone.nope"_s),
                 u"yasb-addons has no addon 'someone.nope'. Run 'yasbc addons search <text>' to look for one.\n"_s);

        const QVariantMap clock = widgets::builtinManifest(u"Clock"_s);
        const QString version = clock[u"version"_s].toString();
        QCOMPARE(typed.run(u"show clock"_s),
                 u"Found Clock [Clock]\nVersion: %1\nAuthor: YASB\nType: widget\nDescription: %2\nReleased: %3\n"_s.arg(
                     version, clock[u"description"_s].toString(), clock[u"released"_s].toString()));
        QCOMPARE(typed.run(u"show nope"_s),
                 u"YASB has no widget 'nope'. Run 'yasbc addons search nope' to look for an addon.\n"_s);
        QVERIFY(typed.run(u"show clock"_s, true)
                    .startsWith(u"Found \033[96mClock [Clock]\033[0m\n\033[1mVersion:\033[0m "_s));
        typed.run(u"install clock"_s);
        QVERIFY(typed.run(u"show Clock"_s).endsWith(u"Installed: %1\n"_s.arg(version)));
    }

    void yasbsOwnWidgets()
    {
        Typed typed;
        QVERIFY(typed.run(u"list"_s).startsWith(u"No addons or copies of YASB's widgets in "_s));
        QVERIFY(typed.run(u"install clock"_s).startsWith(u"Installed Clock settings to "_s));
        const QString file = paths::widgetsDir() + u"/Clock/Clock.qml"_s;
        QVERIFY(testkit::read(file).contains("        format: \"HH:mm\""));
        QVERIFY(typed.run(u"install Clock"_s).contains(u"Use --force to replace it"_s));
        QCOMPARE(typed.run(u"install nothing"_s),
                 u"YASB has no widget 'nothing'. Run 'yasbc addons search nothing' to look for an addon.\n"_s);
        QCOMPARE(typed.cells(u"list"_s, 2).first(3), (QStringList{u"Clock"_s, u"Clock"_s, u"widget"_s}));

        const QString manifest = paths::widgetsDir() + u"/Clock/manifest.json"_s;
        const QString version = widgets::builtinManifest(u"Clock"_s)[u"version"_s].toString();
        QVERIFY(testkit::write(manifest,
                               testkit::read(manifest).replace("\"version\": " + version.toUtf8(), "\"version\": 0")));
        QVERIFY(typed.run(u"list"_s).endsWith(u"copy of v0, YASB's Clock is v%1\n"_s.arg(version)));
        QVERIFY(testkit::write(file, testkit::read(file).replace("format: \"HH:mm\"", "format: \"HH\"")));
        QCOMPARE(typed.run(u"update clock"_s), u"Clock: updated to v%1\n"_s.arg(version));
        QVERIFY(testkit::read(file).contains("        format: \"HH\"\n"));
        QVERIFY(typed.run(u"install clock --full --force"_s).startsWith(u"Installed Clock to "_s));
    }

    void aConfigAndALinkAskFirst()
    {
        Typed typed;
        typed.home.config(u"config.yaml"_s, "mine");
        typed.web.publish(u"someone.frame"_s, u"config"_s, {1});
        QCOMPARE(typed.run(u"install someone.frame"_s),
                 u"frame v1 replaces your whole config. Yours is saved first.\n"_s);
        QCOMPARE(testkit::read(paths::configFile()), "mine");
        typed.answer = u"y"_s;
        QVERIFY(typed.run(u"install someone.frame"_s).endsWith(u"\nframe v1 is your config now.\n"_s));
        QVERIFY(!QFileInfo::exists(paths::configFile()));
        typed.web.publish(u"someone.frame"_s, u"config"_s, {1, 2});
        // A config is only updated by its ID, because it replaces the whole config
        QCOMPARE(typed.run(u"update --all"_s),
                 u"someone.frame: v2 replaces your whole config. Run 'yasbc addons update "
                 "someone.frame' for it.\n"_s);
        typed.run(u"update someone.frame"_s);
        QCOMPARE(testkit::read(paths::configDir() + u"/Frame.qml"_s), "// v2\n");

        const QByteArray manifest = testkit::toJson({{u"id"_s, u"someone.note"_s},
                                                     {u"type"_s, u"widget"_s},
                                                     {u"title"_s, u"Note"_s},
                                                     {u"description"_s, u"A note"_s},
                                                     {u"version"_s, 1}});
        typed.web.put(u"https://raw.githubusercontent.com/Someone/note/HEAD/manifest.json"_s, manifest);
        typed.web.put(u"https://github.com/Someone/note/archive/HEAD.zip"_s,
                      zip::make({{u"note-abc/Note.qml"_s, "v1"}, {u"note-abc/manifest.json"_s, manifest}}));
        typed.answer = u"n"_s;
        const QString text = typed.run(u"install https://github.com/Someone/note.git"_s);
        QVERIFY(text.startsWith(u"WARNING: This addon is not from yasb-addons\n\n  Note v1 (widget)\n"_s));
        QVERIFY(text.contains(u"not responsible for any damage"_s));
        QVERIFY(typed.note().isEmpty());
        typed.answer = u"y"_s;
        typed.run(u"install https://github.com/Someone/note.git"_s);
        QCOMPARE(typed.note(), "v1");
    }

    void offline()
    {
        Typed typed;
        typed.web.publish(u"someone.note"_s, u"widget"_s, {1});
        typed.run(u"install someone.note"_s);
        typed.web.setOffline(true);
        QCOMPARE(typed.run(u"update"_s),
                 u"someone.note: could not check for an update: could not reach the server\n"_s);
        QCOMPARE(typed.code, 1);
        // The built-in widgets are still listed
        QVERIFY(typed.run(u"search clock"_s).endsWith(u"Could not search yasb-addons: could not reach the server\n"_s));
    }
};

YASB_TEST(TestAddonsCli)
#include "tst_addons_cli.moc"
