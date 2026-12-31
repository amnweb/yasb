#include "app/lifecycle.h"

#include "config/dotenv.h"
#include "win/windows.h"

#include <QCoreApplication>
#include <QDebug>
#include <QProcess>

namespace {

void quit()
{
    // An open tray menu runs its own message loop, which would keep YASB from exiting
    EndMenu();
    QMetaObject::invokeMethod(qApp, [] { QCoreApplication::exit(); }, Qt::QueuedConnection);
}

} // namespace

void lifecycle::restart(const QString &reason)
{
    static bool restarting = false;
    if (std::exchange(restarting, true)) {
        qWarning() << "Reload already in progress, ignoring additional reload request.";
        return;
    }
    qInfo().noquote() << reason;
    QStringList arguments = QCoreApplication::arguments().sliced(1);
    if (const QString wait = QString::fromLatin1(RESTART_WAIT); !arguments.contains(wait))
        arguments.append(wait);
    // The new process loads .env itself, so don't pass on the values this process has loaded from it
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (const QString &name : dotenv::loadedNames())
        environment.remove(name);
    QProcess process;
    process.setProgram(QCoreApplication::applicationFilePath());
    process.setArguments(arguments);
    process.setProcessEnvironment(environment);
    if (!process.startDetached()) {
        qCritical().noquote() << "Could not start YASB again:" << process.errorString();
        restarting = false;
        return;
    }
    quit();
}

void lifecycle::exit(const QString &reason)
{
    qInfo().noquote() << reason;
    quit();
}
