#include "services/process/process_runner.h"
#include "services/process/program_run.h"
#include "support/testing.h"
#include "win/shell/shell.h"

#include <QSemaphore>

#include <tlhelp32.h>

#include <atomic>
#include <cstdio>
#include <iostream>

namespace {

// Runs this program as a child process that prints the output for a test
QStringList child(const QStringList &arguments)
{
    return QStringList{QDir::toNativeSeparators(QCoreApplication::applicationFilePath()), u"--child"_s} + arguments;
}

int runChild(int argc, char *argv[])
{
    const std::string_view what = argc > 2 ? argv[2] : "";
    if (what == "arguments") {
        for (int index = 3; index < argc; ++index)
            std::printf("%s\n", argv[index]);
    } else if (what == "file") {
        std::FILE *file = nullptr;
        char text[256]{};
        fopen_s(&file, argv[3], "r");
        std::fread(text, 1, sizeof text - 1, file);
        std::fclose(file);
        if (std::string_view(text) == "fail") {
            std::fputs("disk full\n", stderr);
            return 3;
        }
        std::puts(text);
    } else if (what == "lines") {
        for (int index = 3; index < argc; ++index) {
            std::puts(argv[index]);
            std::fflush(stdout);
            Sleep(50);
        }
    } else if (what == "sleep") {
        // Longer than a test waits, so that it only ends in time if it is stopped
        Sleep(120'000);
    } else if (what == "input") {
        std::printf("%d", std::cin.get() == EOF ? 0 : 1);
    } else if (what == "bytes") {
        std::fwrite("\x81 \x8e", 1, 3, stdout);
    } else if (what == "endless") {
        while (std::puts("hello") >= 0) {
        }
    }
    return 0;
}

// Blocks the thread that starts all programs, like an antivirus program that scans a new one
class SlowStart
{
public:
    SlowStart()
    {
        auto *run = new ProgramRun({});
        QMetaObject::invokeMethod(
            run, [state = m_state] { state->gaveUp = !state->go.tryAcquire(1, testkit::LONGEST_WAIT); },
            Qt::QueuedConnection);
        run->abandon();
    }
    ~SlowStart() { goOn(); }
    Q_DISABLE_COPY_MOVE(SlowStart)

    void goOn() { m_state->go.release(); }
    // Whether something has waited for the blocked thread
    bool gaveUp() const { return m_state->gaveUp; }

private:
    struct State
    {
        QSemaphore go;
        std::atomic_bool gaveUp = false;
    };
    std::shared_ptr<State> m_state = std::make_shared<State>();
};

} // namespace

class TestProcess : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void namesTheProgramOfACommand_data()
    {
        QTest::addColumn<QVariant>("command");
        QTest::addColumn<QString>("name");
        QTest::newRow("name") << QVariant(u"taskmgr"_s) << u"taskmgr"_s;
        QTest::newRow("arguments") << QVariant(u"wt -p PowerShell"_s) << u"wt"_s;
        QTest::newRow("quoted") << QVariant(uR"("C:\Program Files\App\app.exe" --new "a b")"_s)
                                << uR"(C:\Program Files\App\app.exe)"_s;
        QTest::newRow("list") << QVariant(QStringList{u"wt"_s, u"-p"_s}) << u"wt"_s;
        QTest::newRow("empty") << QVariant(QString()) << QString();
    }
    void namesTheProgramOfACommand()
    {
        QFETCH(QVariant, command);
        QTEST(ProgramRun::programName(command), "name");
    }

    void quotesArguments()
    {
        QCOMPARE(win::joinArguments({u"-p"_s, u"My Profile"_s}), u"-p \"My Profile\""_s);
        QCOMPARE(win::joinArguments({uR"(a "b")"_s, QString(), uR"(C:\x y\)"_s}),
                 u"\"a \\\"b\\\"\" \"\" \"C:\\x y\\\\\""_s);
    }

    void aCommandLineKeepsItsQuotes_data()
    {
        QTest::addColumn<bool>("shell");
        QTest::newRow("directly") << false;
        QTest::newRow("through cmd.exe") << true;
    }
    void aCommandLineKeepsItsQuotes()
    {
        QFETCH(bool, shell);
        Process process;
        process.setShell(shell);
        process.setCommand(u"\"%1\" --child arguments \"Authorization: Bearer KEY\""_s.arg(child({}).first()));
        QSignalSpy finished(&process, &Process::finished);
        process.run();
        QVERIFY(process.running());
        QVERIFY(finished.wait(testkit::LONGEST_WAIT));
        QCOMPARE(process.output(), QVariant(u"Authorization: Bearer KEY"_s));
        QCOMPARE(process.exitCode(), 0);
        QCOMPARE(process.error(), QString());
        QVERIFY(!process.running());
        QVERIFY(process.lastRun() > 0);
    }

    void aListPassesExactArguments()
    {
        Process process;
        process.setCommand(child({u"arguments"_s, uR"(a "b")"_s, u"c d"_s}));
        QSignalSpy finished(&process, &Process::finished);
        process.run();
        QVERIFY(finished.wait(testkit::LONGEST_WAIT));
        QCOMPARE(process.output(), QVariant(u"a \"b\"\nc d"_s));
    }

    void aFailedRunKeepsTheLastGoodResult()
    {
        // A command that prints the content of a file
        const QString file = m_home.path(u"answer.txt"_s);
        Process process;
        process.setFormat(u"json"_s);
        process.setCommand(child({u"file"_s, file}));
        QSignalSpy finished(&process, &Process::finished), failed(&process, &Process::failed);

        testkit::write(file, R"({"ok": 1})");
        process.run();
        QVERIFY(finished.wait(testkit::LONGEST_WAIT));
        const QVariantMap good{{u"ok"_s, 1}};
        QCOMPARE(process.data().toMap(), good);
        QCOMPARE(process.output(), QVariant(uR"({"ok": 1})"_s));

        testkit::write(file, "not json");
        testkit::expectLog(QtWarningMsg, u"is not JSON"_s);
        process.run();
        QVERIFY(failed.wait(testkit::LONGEST_WAIT));
        QVERIFY(process.error().startsWith(u"The output is not JSON"_s));
        QCOMPARE(process.data().toMap(), good);
        QCOMPARE(process.output(), QVariant(uR"({"ok": 1})"_s));

        testkit::write(file, "fail");
        testkit::expectLog(QtWarningMsg, u"disk full"_s);
        process.run();
        QVERIFY(failed.wait(testkit::LONGEST_WAIT));
        QCOMPARE(process.exitCode(), 3);
        QCOMPARE(process.error(), u"Exited with code 3: disk full"_s);
        QCOMPARE(process.errorOutput().trimmed(), u"disk full"_s);
        QCOMPARE(process.data().toMap(), good);
    }

    void jsonCanBeAnyValue_data()
    {
        QTest::addColumn<QString>("json");
        QTest::addColumn<QVariant>("value");
        QTest::newRow("number") << u"42"_s << QVariant(42);
        QTest::newRow("text") << u"\"a\""_s << QVariant(u"a"_s);
        QTest::newRow("list") << u"[1, 2]"_s << QVariant(QVariantList{1, 2});
        QTest::newRow("true") << u"true"_s << QVariant(true);
    }
    void jsonCanBeAnyValue()
    {
        QFETCH(QString, json);
        QFETCH(QVariant, value);
        Process process;
        process.setFormat(u"json"_s);
        process.setCommand(child({u"arguments"_s, json}));
        QSignalSpy finished(&process, &Process::finished);
        process.run();
        QVERIFY(finished.wait(testkit::LONGEST_WAIT));
        QCOMPARE(process.data().toString(), value.toString());
        QCOMPARE(process.data().toList(), value.toList());
    }

    void eachLineArrivesAsItIsPrinted()
    {
        Process process;
        process.setFormat(u"lines"_s);
        process.setCommand(child({u"lines"_s, u"one"_s, u"two"_s}));
        QSignalSpy received(&process, &Process::received), finished(&process, &Process::finished);
        bool ranMeanwhile = false;
        connect(&process, &Process::received, this, [&](const QVariant &line) {
            if (line == u"one"_s)
                ranMeanwhile = process.running();
        });
        process.run();
        QVERIFY(finished.wait(testkit::LONGEST_WAIT));
        QCOMPARE(received.size(), 2);
        QCOMPARE(received[1][0].value<QVariant>(), QVariant(u"two"_s));
        QCOMPARE(process.output(), QVariant(u"two"_s));
        QVERIFY(ranMeanwhile);
    }

    void aJsonLineThatIsNoneIsAnError()
    {
        Process process;
        process.setFormat(u"jsonLines"_s);
        process.setCommand(child({u"lines"_s, uR"({"n": 1})"_s, u"no"_s, uR"({"n": 2})"_s}));
        QSignalSpy received(&process, &Process::received), finished(&process, &Process::finished);
        QStringList errors;
        connect(&process, &Process::changed, this, [&] {
            if (!process.error().isEmpty())
                errors.append(process.error());
        });
        process.run();
        QVERIFY(finished.wait(testkit::LONGEST_WAIT));
        QCOMPARE(received.size(), 2);
        QCOMPARE(process.data().toMap(), QVariantMap({{u"n"_s, 2}}));
        QCOMPARE(errors.size(), 1);
        QVERIFY(errors.first().startsWith(u"A line is not JSON"_s));
    }

    void aRunThatTakesTooLongIsStopped()
    {
        Process process;
        process.setTimeout(200);
        process.setCommand(child({u"sleep"_s}));
        QSignalSpy failed(&process, &Process::failed);
        testkit::expectLog(QtWarningMsg, u"Stopped after 200 ms"_s);
        process.run();
        QVERIFY(failed.wait(testkit::LONGEST_WAIT));
        QCOMPARE(process.error(), u"Stopped after 200 ms"_s);
        QVERIFY(!process.running());
    }

    void aRunStoppedWithKillLogsNoWarning()
    {
        QTest::failOnWarning();
        Process process;
        process.setCommand(child({u"sleep"_s}));
        QSignalSpy failed(&process, &Process::failed);
        process.run();
        process.kill();
        QVERIFY(failed.wait(testkit::LONGEST_WAIT));
        QCOMPARE(process.error(), u"Stopped"_s);
        QCOMPARE(process.exitCode(), 1);
    }

    // A script with a loop that never ends must not fill the memory of YASB
    void anEndlessProgramIsStopped()
    {
        Process process;
        process.setCommand(child({u"endless"_s}));
        QSignalSpy failed(&process, &Process::failed);
        testkit::expectLog(QtWarningMsg, u"Printed more than 16 MB"_s);
        process.run();
        QVERIFY(failed.wait(testkit::LONGEST_WAIT));
        QCOMPARE(process.error(), u"Printed more than 16 MB"_s);
        QCOMPARE(process.output(), QVariant(QString()));
    }

    // Its lines are wanted, so it isn't stopped, but it has to wait for YASB
    void endlessLinesDoNotHoldUpAnything()
    {
        Process endless, other;
        endless.setFormat(u"lines"_s);
        endless.setCommand(child({u"endless"_s}));
        QSignalSpy received(&endless, &Process::received), failed(&endless, &Process::failed);
        endless.run();
        QTRY_VERIFY(!received.isEmpty());
        other.setCommand(child({u"arguments"_s, u"done"_s}));
        other.run();
        QTRY_COMPARE(other.output(), QVariant(u"done"_s));
        QVERIFY(endless.running());
        endless.kill();
        QVERIFY(failed.wait(testkit::LONGEST_WAIT));
        QCOMPARE(endless.error(), u"Stopped"_s);
    }

    void aProgramThatCantStartSaysSo_data()
    {
        QTest::addColumn<QVariant>("command");
        QTest::addColumn<QString>("error");
        QTest::newRow("list") << QVariant(QStringList{u"yasb-no-such-program.exe"_s})
                              << u"Could not start yasb-no-such-program.exe: "_s;
        QTest::newRow("quoted") << QVariant(uR"("C:\No Such Folder\tool.exe" --flag)"_s)
                                << uR"(Could not start C:\No Such Folder\tool.exe: )"_s;
    }
    void aProgramThatCantStartSaysSo()
    {
        QFETCH(QVariant, command);
        QFETCH(QString, error);
        Process process;
        process.setShell(false);
        process.setCommand(command);
        QSignalSpy failed(&process, &Process::failed);
        testkit::expectLog(QtWarningMsg, u"Could not start"_s);
        process.run();
        QVERIFY(failed.wait(testkit::LONGEST_WAIT));
        QVERIFY2(process.error().startsWith(error) && process.error().size() > error.size(),
                 qPrintable(process.error()));
        QCOMPARE(process.exitCode(), -1);
        QVERIFY(!process.running());
    }

    void anUnknownEncodingEndsTheRun()
    {
        Process process;
        process.setEncoding(u"no-such-encoding"_s);
        process.setCommand(child({u"input"_s}));
        QSignalSpy failed(&process, &Process::failed);
        testkit::expectLog(QtWarningMsg, u"Unknown encoding"_s);
        process.run();
        QVERIFY(failed.wait(testkit::LONGEST_WAIT));
        QCOMPARE(process.error(), u"Unknown encoding no-such-encoding"_s);
        QVERIFY(!process.running());
    }

    void theOutputIsReadInItsEncoding()
    {
        Process process;
        process.setEncoding(u"cp1250"_s);
        process.setCommand(child({u"bytes"_s}));
        QSignalSpy finished(&process, &Process::finished);
        process.run();
        QVERIFY(finished.wait(testkit::LONGEST_WAIT));
        QCOMPARE(process.output().toString().last(1), u"\u017d"_s);
        // This isn't valid UTF-8, so the code page of the console is used
        process.setEncoding({});
        process.run();
        QVERIFY(finished.wait(testkit::LONGEST_WAIT));
        QCOMPARE(process.output().toString().size(), 3);
        QVERIFY(!process.output().toString().contains(QChar::ReplacementCharacter));
    }

    void knowsEncodingsByName_data()
    {
        QTest::addColumn<QByteArray>("bytes");
        QTest::addColumn<QString>("text");
        QTest::newRow("utf-8") << QByteArray("\xc5\xbd") << u"\u017d"_s;
        QTest::newRow("cp1252") << QByteArray("\x80") << u"\u20ac"_s;
        QTest::newRow("windows-1251") << QByteArray("\xff") << u"\u044f"_s;
        QTest::newRow("latin-1") << QByteArray("\xe9") << u"\u00e9"_s;
        QTest::newRow("iso-8859-2") << QByteArray("\xae") << u"\u017d"_s;
        QTest::newRow("shift_jis") << QByteArray("\x82\xa0") << u"\u3042"_s;
        QTest::newRow("utf-16-le") << QByteArray("\x7d\x01", 2) << u"\u017d"_s;
        QTest::newRow("cp850") << QByteArray("\x82") << u"\u00e9"_s;
    }
    void knowsEncodingsByName()
    {
        QFETCH(QByteArray, bytes);
        const auto decoder = TextDecoder::forName(QString::fromLatin1(QTest::currentDataTag()));
        QVERIFY(decoder.has_value());
        QTEST(decoder->decode(bytes), "text");
    }

    void aProgramThatReadsItsInputEnds()
    {
        Process process;
        process.setCommand(child({u"input"_s}));
        QSignalSpy finished(&process, &Process::finished);
        process.run();
        QVERIFY(finished.wait(testkit::LONGEST_WAIT));
        QCOMPARE(process.output(), QVariant(u"0"_s));
    }

    // Starting a program can take seconds if an antivirus program scans it
    void aSlowStartDoesNotHoldUpTheBar()
    {
        SlowStart slow;
        Process process;
        process.setCommand(child({u"arguments"_s, u"done"_s}));
        QSignalSpy finished(&process, &Process::finished);
        process.run();
        process.kill();
        process.run();
        QVERIFY(process.running());
        QVERIFY(!slow.gaveUp());
        slow.goOn();
        QTRY_VERIFY(!process.running());
        QCOMPARE(process.error(), u"Stopped"_s);
        process.run();
        QVERIFY(finished.wait(testkit::LONGEST_WAIT));
        QCOMPARE(process.output(), QVariant(u"done"_s));
    }

    void destroyingAWidgetStopsItsProgramAtOnce()
    {
        testkit::failOnWarnings();
        std::optional<SlowStart> slow;
        {
            Process process;
            process.setFormat(u"lines"_s);
            process.setCommand(child({u"sleep"_s}));
            process.run();
            QTRY_VERIFY(childProcess() != 0);
            slow.emplace();
        }
        // The widget was destroyed without waiting for the thread of its program
        QVERIFY(!slow->gaveUp());
        slow->goOn();
        QTRY_VERIFY(childProcess() == 0);
    }

    void aReceiverCanDeleteTheProcess()
    {
        auto *process = new Process;
        process->setFormat(u"lines"_s);
        process->setCommand(child({u"arguments"_s, u"one"_s, u"two"_s, u"three"_s}));
        int lines = 0;
        connect(process, &Process::received, this, [&] {
            ++lines;
            delete process;
        });
        process->run();
        QTRY_COMPARE(lines, 1);
        QTest::qWait(200);
        QCOMPARE(lines, 1);
    }

    void runsRepeatButNeverOverlap()
    {
        Process process;
        process.setCommand(child({u"lines"_s, u"tick"_s}));
        process.setInterval(20);
        QSignalSpy finished(&process, &Process::finished);
        int running = 0, most = 0;
        bool was = false;
        connect(&process, &Process::changed, this, [&] {
            if (process.running() != was) {
                was = process.running();
                running += was ? 1 : -1;
                most = std::max(most, running);
            }
        });
        QTRY_VERIFY(process.running());
        process.run();
        QTRY_VERIFY(finished.size() >= 3);
        QCOMPARE(most, 1);
        process.setActive(false);
        QTRY_VERIFY(!process.running());
        const qsizetype runs = finished.size();
        QTest::qWait(150);
        QCOMPARE(finished.size(), runs);
    }

    void anInactiveWidgetDoesNotPoll()
    {
        Process process;
        process.setCommand(child({u"arguments"_s, u"tick"_s}));
        process.setInterval(60'000);
        process.setActive(false);
        QTest::qWait(100);
        QVERIFY(!process.running());
        process.setActive(true);
        QTRY_COMPARE(process.output(), QVariant(u"tick"_s));
    }

    void qmlWidgetsUseItWithAList()
    {
        QQmlEngine engine;
        QQmlComponent component(&engine);
        QString program = child({}).first();
        program.replace(u'\\', u'/');
        component.setData(uR"(
            import QtQml
            import Yasb
            QtObject {
                property Process proc: Process {
                    command: ["%1", "--child", "arguments", "[1, 2, 3]"]
                    format: "json"
                    Component.onCompleted: run()
                }
                property int total: proc.data ? proc.data.reduce((sum, n) => sum + n, 0) : 0
            })"_s.arg(program)
                              .toUtf8(),
                          {});
        const std::unique_ptr<QObject> object(component.create());
        QVERIFY2(object != nullptr, qPrintable(component.errorString()));
        QTRY_COMPARE(object->property("total").toInt(), 6);
    }

private:
    // Returns a running child process of this program
    static DWORD childProcess()
    {
        DWORD found = 0;
        const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        PROCESSENTRY32W entry{.dwSize = sizeof entry};
        for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
            if (entry.th32ParentProcessID == GetCurrentProcessId()
                && std::wstring_view(entry.szExeFile) == L"tst_process.exe")
                found = entry.th32ProcessID;
        }
        CloseHandle(snapshot);
        return found;
    }

    testkit::Home m_home;
};

int main(int argc, char *argv[])
{
    if (argc > 1 && std::string_view(argv[1]) == "--child")
        return runChild(argc, argv);
    return testkit::run<TestProcess>(argc, argv);
}

#include "tst_process.moc"
