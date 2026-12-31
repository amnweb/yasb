#include "win/shell/shell.h"

#include "core/background.h"
#include "core/settings.h"

#include <QDebug>
#include <QDir>

#include <objbase.h>
#include <shellapi.h>

namespace {
constexpr wchar_t RUN_KEY[] = LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\Run)";
const QString VALUE = QString::fromLatin1(settings::APP_NAME);

void executeNow(const wchar_t *verb, const QString &target, const QString &parameters, const QString &directory,
                int show)
{
    SHELLEXECUTEINFOW info{.cbSize = sizeof info, .fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI};
    info.lpVerb = verb;
    info.lpFile = win::wide(target);
    info.lpParameters = parameters.isEmpty() ? nullptr : win::wide(parameters);
    info.lpDirectory = directory.isEmpty() ? nullptr : win::wide(directory);
    info.nShow = show;
    // ERROR_CANCELLED means that the user has rejected the UAC prompt
    if (!ShellExecuteExW(&info) && GetLastError() != ERROR_CANCELLED)
        qWarning().noquote() << "Could not open" << target << "-" << win::errorText();
}

void execute(const wchar_t *verb, const QString &target, const QString &parameters, const QString &directory,
             int show = SW_SHOWNORMAL)
{
    // ShellExecute returns after the program was started, which can take a long time
    background::start([=] { executeNow(verb, target, parameters, directory, show); }, COINIT_APARTMENTTHREADED);
}

} // namespace

void win::shellOpen(const QString &target, const QString &parameters, const QString &directory)
{
    execute(nullptr, target, parameters, directory);
}

void win::shellOpenAndWait(const QString &target)
{
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    executeNow(nullptr, target, {}, {}, SW_SHOWNORMAL);
    if (SUCCEEDED(com))
        CoUninitialize();
}

void win::shellOpenHidden(const QString &program, const QString &parameters)
{
    execute(nullptr, program, parameters, {}, SW_HIDE);
}

void win::showInExplorer(const QString &path)
{
    shellOpen(u"explorer.exe"_s, u"/select,\"%1\""_s.arg(QDir::toNativeSeparators(path)));
}

void win::runAsAdmin(const QString &program, const QString &parameters)
{
    execute(L"runas", program, parameters, {});
}

void win::runAsOtherUser(const QString &program, const QString &parameters)
{
    execute(L"runasuser", program, parameters, {});
}

QStringList win::programArguments()
{
    QStringList arguments;
    int count = 0;
    LPWSTR *const words = CommandLineToArgvW(GetCommandLineW(), &count);
    for (int index = 1; index < count; ++index)
        arguments.append(QString::fromWCharArray(words[index]));
    LocalFree(words);
    return arguments;
}

QString win::joinArguments(const QStringList &arguments)
{
    QStringList quoted;
    for (const QString &argument : arguments) {
        if (!argument.isEmpty() && !argument.contains(u' ') && !argument.contains(u'\t') && !argument.contains(u'"')) {
            quoted.append(argument);
            continue;
        }
        // Backslashes only have to be escaped before a quote
        QString text(u'"');
        qsizetype backslashes = 0;
        for (const QChar letter : argument) {
            if (letter == u'"')
                text.append(QString(backslashes + 1, u'\\'));
            backslashes = letter == u'\\' ? backslashes + 1 : 0;
            text.append(letter);
        }
        quoted.append(text + QString(backslashes, u'\\') + u'"');
    }
    return quoted.join(u' ');
}

QString win::expandEnvironment(const QString &text)
{
    if (!text.contains(u'%'))
        return text;
    wchar_t expanded[MAX_PATH * 4];
    const DWORD size = ExpandEnvironmentStringsW(wide(text), expanded, DWORD(std::size(expanded)));
    return size > 0 && size <= std::size(expanded) ? QString::fromWCharArray(expanded) : text;
}

bool win::autostart::isEnabled()
{
    return RegGetValueW(HKEY_CURRENT_USER, RUN_KEY, wide(VALUE), RRF_RT_ANY, nullptr, nullptr, nullptr)
           == ERROR_SUCCESS;
}

bool win::autostart::enable(const QString &program)
{
    const QString path = QDir::toNativeSeparators(program);
    const LSTATUS status = RegSetKeyValueW(HKEY_CURRENT_USER, RUN_KEY, wide(VALUE), REG_SZ, wide(path),
                                           DWORD((path.size() + 1) * sizeof(wchar_t)));
    if (status != ERROR_SUCCESS)
        qCritical().noquote() << "Failed to add YASB to startup:" << errorText(DWORD(status));
    return status == ERROR_SUCCESS;
}

bool win::autostart::disable()
{
    const LSTATUS status = RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN_KEY, wide(VALUE));
    if (status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND)
        return true;
    qCritical().noquote() << "Failed to remove YASB from startup:" << errorText(DWORD(status));
    return false;
}
