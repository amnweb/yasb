#include "services/updates/update_terminal.h"

#include "core/background.h"
#include "win/handle.h"
#include "win/system/run_program.h"

#include <QDir>
#include <QStandardPaths>

namespace {

QString powershell()
{
    const QString newest = QStandardPaths::findExecutable(u"pwsh"_s);
    return newest.isEmpty() ? QStandardPaths::findExecutable(u"powershell"_s) : newest;
}

// Encoded as Base64, so that quotes in the command don't cause problems
QStringList argumentsFor(const QString &script)
{
    const QByteArray utf16(reinterpret_cast<const char *>(script.utf16()), script.size() * 2);
    // The scripts of Scoop aren't signed. This only changes the policy for this process, like the command of Scoop
    // does.
    return {u"-NoLogo"_s,      u"-NoProfile"_s,      u"-ExecutionPolicy"_s,
            u"Unrestricted"_s, u"-EncodedCommand"_s, QString::fromLatin1(utf16.toBase64())};
}

} // namespace

QString terminal::quoted(const QString &text)
{
    QString result = u"'"_s;
    for (const QChar character : text) {
        // PowerShell also accepts typographic quotes
        if (u"'\u2018\u2019\u201A\u201B"_s.contains(character))
            result += character;
        result += character;
    }
    return result + u'\'';
}

void terminal::run(const QString &title, const QStringList &commands)
{
    const QString script = u"$Host.UI.RawUI.WindowTitle = %1; %2; Write-Host ''; "
                           "$null = Read-Host 'Done. Press Enter to close'"_s.arg(quoted(title),
                                                                                  commands.join(u"; "_s));
    const QString program = powershell();
    std::wstring command = u"\"%1\" %2"_s.arg(QDir::toNativeSeparators(program), argumentsFor(script).join(u' '))
                               .toStdWString();
    STARTUPINFOW startup{.cb = sizeof startup};
    PROCESS_INFORMATION process{};
    if (program.isEmpty()
        || !CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NEW_CONSOLE, nullptr, nullptr,
                           &startup, &process)) {
        qWarning().noquote() << "Could not open a terminal:" << win::errorText(GetLastError());
        throw background::Failure{u"Could not open a terminal to update in."_s};
    }
    CloseHandle(process.hThread);
    const win::Handle running(process.hProcess);
    WaitForSingleObject(running.get(), INFINITE);
}

QByteArray terminal::output(const QString &command, std::chrono::milliseconds patience)
{
    const QString script = u"[Console]::OutputEncoding = [Text.UTF8Encoding]::new(); "_s + command;
    const win::ProgramOutput result = win::runProgram(powershell(), argumentsFor(script), int(patience.count()));
    if (result.exitCode == -1)
        throw background::Failure{u"It could not be started, or took longer than %1 minutes to answer."_s.arg(
            std::chrono::duration_cast<std::chrono::minutes>(patience).count())};
    return result.output.trimmed();
}
