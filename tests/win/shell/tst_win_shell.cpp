#include "support/testing.h"
#include "win/shell/shell.h"
#include "win/shell/shortcut.h"

#include <propsys.h>

#include <propkey.h>
#include <propvarutil.h>
#include <shellapi.h>
#include <shlobj_core.h>
#include <winrt/base.h>

namespace {

const QString SYSTEM = QDir::toNativeSeparators(qEnvironmentVariable("SystemRoot")) + u"\\System32\\"_s;
const QUuid ACTIVATOR(u"{6f0ab5a2-3b1b-4c7e-9a52-0d5f3a1c7e11}"_s);

// Creates a shortcut like an installer does
void makeShortcut(const QString &path)
{
    const auto link = winrt::create_instance<IShellLinkW>(CLSID_ShellLink);
    winrt::check_hresult(link->SetPath(win::wide(SYSTEM + u"cmd.exe"_s)));
    winrt::check_hresult(link->SetArguments(L"/c \"one two\""));
    winrt::check_hresult(link->SetWorkingDirectory(L"%SystemRoot%\\System32"));
    winrt::check_hresult(link->SetDescription(L"Čaj & \u8336"));
    winrt::check_hresult(link->SetIconLocation(L"%SystemRoot%\\System32\\shell32.dll", 3));
    const auto store = link.as<IPropertyStore>();
    PROPVARIANT value;
    winrt::check_hresult(InitPropVariantFromString(L"Yasb.Tests.Shortcut", &value));
    winrt::check_hresult(store->SetValue(PKEY_AppUserModel_ID, value));
    PropVariantClear(&value);
    winrt::check_hresult(InitPropVariantFromCLSID(GUID(ACTIVATOR), &value));
    winrt::check_hresult(store->SetValue(PKEY_AppUserModel_ToastActivatorCLSID, value));
    PropVariantClear(&value);
    winrt::check_hresult(store->Commit());
    winrt::check_hresult(link.as<IPersistFile>()->Save(win::wide(path), TRUE));
}

} // namespace

class TestWinShell : public QObject
{
    Q_OBJECT

    const testkit::Home m_home;

private Q_SLOTS:
    void initTestCase() { CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); }

    void aShortcutIsRead()
    {
        const QString path = QDir::toNativeSeparators(m_home.path(u"app.lnk"_s));
        makeShortcut(path);
        const auto shortcut = win::readShortcut(path);
        QVERIFY(shortcut.has_value());
        QCOMPARE(shortcut->target.toLower(), (SYSTEM + u"cmd.exe"_s).toLower());
        QCOMPARE(shortcut->arguments, u"/c \"one two\""_s);
        QCOMPARE(shortcut->description, u"Čaj & \u8336"_s);
        // Both paths contain a variable in the file
        QCOMPARE(shortcut->directory.toLower(), SYSTEM.chopped(1).toLower());
        QCOMPARE(shortcut->iconFile.toLower(), (SYSTEM + u"shell32.dll"_s).toLower());
        QCOMPARE(shortcut->iconIndex, 3);
        QCOMPARE(shortcut->appId, u"Yasb.Tests.Shortcut"_s);
        QCOMPARE(shortcut->toastActivator, ACTIVATOR);
    }

    void noShortcut()
    {
        QVERIFY(!win::readShortcut(m_home.path(u"missing.lnk"_s)));
        const QString path = m_home.path(u"text.lnk"_s);
        QVERIFY(testkit::write(path, "This is no shortcut"));
        QVERIFY(!win::readShortcut(QDir::toNativeSeparators(path)));
    }

    void variablesAreFilledIn()
    {
        qputenv("YASB_TEST_NAME", "a value");
        QCOMPARE(win::expandEnvironment(u"x\\%YASB_TEST_NAME%\\y"_s), u"x\\a value\\y"_s);
        QCOMPARE(win::expandEnvironment(u"%YASB_TEST_UNKNOWN% 100%"_s), u"%YASB_TEST_UNKNOWN% 100%"_s);
        QCOMPARE(win::expandEnvironment(QString()), QString());
        qunsetenv("YASB_TEST_NAME");
    }

    // Checks the result with the parser of Windows
    void argumentsArriveAsTheyWere()
    {
        const QStringList arguments{u"plain"_s,      u"two words"_s,     QString(),        u"C:\\with space\\"_s,
                                    u"say \"hi\""_s, u"back\\\"slash"_s, u"C:\\plain\\"_s, u"tab\there"_s,
                                    u"Čaj \u8336"_s};
        const QString line = u"program.exe "_s + win::joinArguments(arguments);
        int count = 0;
        LPWSTR *const words = CommandLineToArgvW(win::wide(line), &count);
        QStringList arrived;
        for (int index = 1; index < count; ++index)
            arrived.append(QString::fromWCharArray(words[index]));
        LocalFree(words);
        QCOMPARE(arrived, arguments);
    }
};

YASB_TEST(TestWinShell)
#include "tst_win_shell.moc"
