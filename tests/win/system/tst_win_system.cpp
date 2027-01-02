#include "support/testing.h"
#include "win/system/data_protection.h"
#include "win/system/process.h"
#include "win/system/run_program.h"

#include <QElapsedTimer>
#include <QProcess>

namespace {

const QString SYSTEM = QDir::toNativeSeparators(qEnvironmentVariable("SystemRoot")) + u"\\System32\\"_s;
const QString CMD = SYSTEM + u"cmd.exe"_s;

} // namespace

class TestWinSystem : public QObject
{
    Q_OBJECT

    const testkit::Home m_home;

private Q_SLOTS:
    void thisProgramIsListed()
    {
        const QString program = QFileInfo(QCoreApplication::applicationFilePath()).fileName();
        const auto processes = win::runningProcesses();
        const auto own = std::ranges::find(processes, GetCurrentProcessId(), &win::RunningProcess::id);
        QVERIFY(own != processes.end());
        QCOMPARE(own->program.toLower(), program.toLower());
        QVERIFY(own->parent != 0);
        QVERIFY(win::isProcessRunning(program.toUpper()));
        QVERIFY(!win::isProcessRunning(u"yasb-no-such-program.exe"_s));
    }

    void whatWindowsKnowsOfThisProgram()
    {
        const DWORD own = GetCurrentProcessId();
        QCOMPARE(QFileInfo(win::processPath(own)), QFileInfo(QCoreApplication::applicationFilePath()));
        QCOMPARE(win::processCommandLine(own), QString::fromWCharArray(GetCommandLineW()));
        QVERIFY(win::processMemory(own) > 1024 * 1024);
        // It isn't a packaged app
        QCOMPARE(win::processAppId(own), QString());
    }

    void noProcess()
    {
        QCOMPARE(win::processPath(0), QString());
        QCOMPARE(win::processCommandLine(0), QString());
        QCOMPARE(win::processMemory(0), quint64(0));
        QCOMPARE(win::processAppId(0), QString());
        QCOMPARE(win::processAppName(0), QString());
        QVERIFY(!win::endProcess(0));
    }

    void anotherProgramIsReadAndEnded()
    {
        QProcess other;
        // Waits for input that never arrives
        other.start(CMD, {u"/d"_s, u"/k"_s, u"rem"_s, u"Čaj \u8336"_s});
        QVERIFY(other.waitForStarted());
        const DWORD id = DWORD(other.processId());
        QCOMPARE(win::processPath(id).toLower(), CMD.toLower());
        QVERIFY(win::processCommandLine(id).endsWith(u"/d /k rem \"Čaj \u8336\""_s));
        QCOMPARE(win::processAppName(id), win::fileVersionString(CMD, u"FileDescription"_s));
        QVERIFY(!win::processAppName(id).isEmpty());
        QVERIFY(win::endProcess(id));
        QVERIFY(other.waitForFinished());
        QCOMPARE(other.exitCode(), 1);
    }

    void versionsOfFiles()
    {
        const QString library = SYSTEM + u"kernel32.dll"_s;
        QCOMPARE(win::fileVersionString(library, u"CompanyName"_s), u"Microsoft Corporation"_s);
        QVERIFY(!win::fileVersionString(library, u"FileDescription"_s).isEmpty());
        QCOMPARE(win::fileVersionString(library, u"NoSuchName"_s), QString());
        const QString plain = m_home.path(u"plain.txt"_s);
        QVERIFY(testkit::write(plain, "no version"));
        QCOMPARE(win::fileVersionString(plain, u"FileDescription"_s), QString());
        QCOMPARE(win::fileVersionString(m_home.path(u"missing.dll"_s), u"FileDescription"_s), QString());
        QCOMPARE(win::fileVersionString(QString(), u"FileDescription"_s), QString());
    }

    void onlyTheSamePurposeReadsProtectedData()
    {
        const QByteArray secret("a secret \0 with a null", 22);
        const QByteArray sealed = win::protectData(secret, "yasb.test.one");
        QVERIFY(!sealed.isEmpty());
        QVERIFY(!sealed.contains("secret"));
        QCOMPARE(win::unprotectData(sealed, "yasb.test.one"), secret);
        testkit::expectLog(QtWarningMsg, u"Windows could not protect or read protected data.*"_s);
        QCOMPARE(win::unprotectData(sealed, "yasb.test.two"), QByteArray());
        testkit::expectLog(QtWarningMsg, u"Windows could not protect or read protected data.*"_s);
        QCOMPARE(win::unprotectData("not sealed", "yasb.test.one"), QByteArray());
    }

    void aProgramsAnswer()
    {
        const auto result = win::runProgram(CMD, {u"/d"_s, u"/c"_s, u"echo hello& exit 3"_s}, 20'000);
        QCOMPARE(result.exitCode, 3);
        QCOMPARE(result.output.trimmed(), "hello");
        testkit::expectLog(QtWarningMsg, u"Could not run.*"_s);
        QCOMPARE(win::runProgram(m_home.path(u"missing.exe"_s), {}, 20'000).exitCode, -1);
    }

    void aProgramThatTakesTooLongIsEnded()
    {
        testkit::expectLog(QtWarningMsg, u"Could not run.*"_s);
        QElapsedTimer time;
        time.start();
        // Sends one ping per second
        QCOMPARE(win::runProgram(SYSTEM + u"ping.exe"_s, {u"-n"_s, u"120"_s, u"127.0.0.1"_s}, 300).exitCode, -1);
        QVERIFY(time.elapsed() < 60'000);
    }

    void errorsHaveATextAndANumber()
    {
        const QString text = win::errorText(ERROR_ACCESS_DENIED);
        QVERIFY(text.contains(u'5'));
        QVERIFY(text.size() > 5);
        QVERIFY(win::build() >= 17763);
    }
};

YASB_TEST(TestWinSystem)
#include "tst_win_system.moc"
