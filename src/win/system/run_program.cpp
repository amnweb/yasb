#include "win/system/run_program.h"

#include <QDebug>
#include <QProcess>

win::ProgramOutput win::runProgram(const QString &program, const QStringList &arguments, int timeout)
{
    QProcess process;
    process.start(program, arguments, QIODevice::ReadOnly);
    if (!process.waitForFinished(timeout)) {
        qWarning().noquote() << "Could not run" << program << arguments.join(u' ') << "-" << process.errorString();
        process.kill();
        process.waitForFinished(1000);
        return {};
    }
    return {process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1, process.readAllStandardOutput()};
}
