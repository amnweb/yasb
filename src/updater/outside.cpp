#include "updater/outside.h"

#include "config/dotenv.h"
#include "core/background.h"
#include "win/system/process.h"

#include <QDeadlineTimer>
#include <QDir>
#include <QProcess>
#include <QThread>

using namespace std::chrono_literals;

namespace {

struct Program
{
    const char *file;
    const char *name;
};
constexpr Program PROGRAMS[] = {
    {"yasb_addons.exe", "YASB Addons"}, {"yasb_cloud.exe", "YASB Cloud"}, {"yasbc.exe", "yasbc"}};

// Ignore programs of other installations, for example from the build folder
QList<DWORD> runsOf(const QString &folder, const QLatin1StringView &file)
{
    const QString path = QDir::toNativeSeparators(folder + u'/' + file);
    QList<DWORD> runs;
    for (const win::RunningProcess &process : win::runningProcesses()) {
        if (process.id != GetCurrentProcessId() && process.program.compare(file, Qt::CaseInsensitive) == 0
            && win::processPath(process.id).compare(path, Qt::CaseInsensitive) == 0)
            runs.append(process.id);
    }
    return runs;
}

} // namespace

void updater::closeOtherPrograms(const QString &folder, std::chrono::milliseconds patience)
{
    // Ask the programs to close. They finish or undo their current work first, so the config is never left incomplete.
    for (const Program &program : PROGRAMS) {
        for (const DWORD process : runsOf(folder, QLatin1StringView(program.file))) {
            if (const HWND window = win::processWindow(process))
                PostMessageW(window, WM_CLOSE, 0, 0);
        }
    }
    const QDeadlineTimer deadline(patience);
    for (const Program &program : PROGRAMS) {
        const QLatin1StringView file(program.file);
        while (!runsOf(folder, file).isEmpty() && !deadline.hasExpired())
            QThread::sleep(100ms);
        for (const DWORD process : runsOf(folder, file)) {
            // Programs without a window can't be closed by the user, for example yasbc log in a terminal, so end them
            // here
            if (win::processWindow(process) != nullptr || !win::endProcess(process))
                throw background::Failure{
                    u"%1 is still running. Close it and try again."_s.arg(QLatin1StringView(program.name))};
        }
    }
}

QString updater::installCommand(const QString &installer, const QString &yasb, const QString &msiexec)
{
    const auto native = [](const QString &path) { return QDir::toNativeSeparators(path); };
    // Starts YASB again even if the user cancels the installer. yasbc is found through PATH, because yasb.exe can be in
    // a different folder after the installation.
    return uR"(start "" /wait "%1" /i "%2" /passive /norestart & if exist "%3" (start "" "%3") else (yasbc start))"_s
        .arg(native(msiexec), native(installer), native(yasb));
}

void updater::startInstaller(const QString &installer)
{
    QProcess process;
    process.setProgram(qEnvironmentVariable("ComSpec", u"cmd.exe"_s));
    process.setNativeArguments(
        u"/d /s /c \"%1\""_s.arg(installCommand(installer, paths::programDir() + u"/yasb.exe"_s, u"msiexec.exe"_s)));
    // Don't use the folder of YASB as working directory, because the installer couldn't replace it
    process.setWorkingDirectory(QDir::tempPath());
    // Remove the variables from .env, because the new process loads this file itself
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (const QString &name : dotenv::loadedNames())
        environment.remove(name);
    process.setProcessEnvironment(environment);
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *arguments) {
        arguments->flags = (arguments->flags & ~DWORD(CREATE_NEW_CONSOLE)) | CREATE_NO_WINDOW;
    });
    if (!process.startDetached())
        throw background::Failure{u"Could not start the installer: "_s + process.errorString()};
}
