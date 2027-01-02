#include "services/power_menu/power_session.h"

#include "app/lifecycle.h"
#include "core/background.h"

#include <QCoreApplication>
#include <QDebug>
#include <QProcess>

#include <powrprof.h>

namespace {

void runShutdown(const QStringList &arguments)
{
    if (!QProcess::startDetached(u"shutdown.exe"_s, arguments))
        qCritical() << "Could not start shutdown.exe";
}

void sleep()
{
    HANDLE token = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token)) {
        TOKEN_PRIVILEGES privileges{.PrivilegeCount = 1};
        privileges.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        LookupPrivilegeValueW(nullptr, SE_SHUTDOWN_NAME, &privileges.Privileges[0].Luid);
        AdjustTokenPrivileges(token, FALSE, &privileges, 0, nullptr, nullptr);
        CloseHandle(token);
    }
    // This returns after the PC has woken up again
    if (!SetSuspendState(FALSE, TRUE, FALSE))
        qCritical().noquote() << "Could not put the PC to sleep:" << win::errorText();
}

} // namespace

void PowerSession::refresh()
{
    m_uptime = int(GetTickCount64() / 1000);
    emit uptimeChanged();
}

QStringList PowerSession::shutdownArguments(const QString &action)
{
    static const QHash<QString, QStringList> arguments{
        {u"signout"_s, {u"/l"_s}},
        {u"restart"_s, {u"/r"_s, u"/t"_s, u"0"_s}},
        {u"shutdown"_s, {u"/s"_s, u"/hybrid"_s, u"/t"_s, u"0"_s}},
        {u"force_restart"_s, {u"/r"_s, u"/f"_s, u"/t"_s, u"0"_s}},
        {u"force_shutdown"_s, {u"/s"_s, u"/f"_s, u"/t"_s, u"0"_s}},
    };
    return arguments.value(action);
}

void PowerSession::run(const QString &action)
{
    if (const QStringList arguments = shutdownArguments(action); !arguments.isEmpty()) {
        // Exit YASB first, so that it can release the reserved screen space and save its data
        connect(qApp, &QCoreApplication::aboutToQuit, qApp, [arguments] { runShutdown(arguments); });
        lifecycle::exit(u"Exiting Application for the power menu: %1"_s.arg(action));
    } else if (action == u"lock"_s) {
        if (!LockWorkStation())
            qCritical().noquote() << "Could not lock the PC:" << win::errorText();
    } else if (action == u"sleep"_s) {
        background::start(sleep);
    } else if (action == u"hibernate"_s) {
        background::start([] { runShutdown({u"/h"_s}); });
    } else {
        qWarning().noquote() << u"Power menu: unknown action '%1'"_s.arg(action);
    }
}
