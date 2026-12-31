#include "app/qt_setup.h"
#include "app/single_instance.h"
#include "app/tool_window.h"
#include "cloud/auto_backup.h"
#include "cloud/cloud.h"
#include "core/paths.h"
#include "qml_types/register_types.h"
#include "services/common/http.h"
#include "win/shell/shell.h"

#include <QGuiApplication>
#include <QIcon>

#include <winrt/base.h>

// yasb_cloud.exe contains the Cloud window. The scheduled task runs it with --auto-backup, which doesn't open a window.

namespace {

const QString NAME = u"Cloud"_s;

int runWindow(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(u"YASB Cloud"_s);
    QGuiApplication::setWindowIcon(QIcon(paths::appIcon()));
    http::useWindowsTls();
    registerQmlTypes();

    Cloud cloud;
    ToolWindow window(NAME, {{u"cloud"_s, QVariant::fromValue(&cloud)}});
    if (window.window() == nullptr)
        return 1;
    window.listen({});
    cloud.start();
    const int code = QGuiApplication::exec();
    cloud.wait();
    return code;
}

int runAutoBackup(int argc, char *argv[])
{
    // Needed for Task Scheduler and notifications
    winrt::init_apartment();
    const QCoreApplication app(argc, argv);
    http::useWindowsTls();
    return cloud::autoBackup();
}

} // namespace

int main(int argc, char *argv[])
{
    // This also works while the window is open
    if (win::programArguments().contains(u"--auto-backup"_s)) {
        cloud::startLog(u"cloud-task.log"_s, true);
        return runAutoBackup(argc, argv);
    }
    if (ToolWindow::tellOpen(NAME))
        return 0;
    cloud::startLog(u"cloud.log"_s, true);
    if (!acquireSingleInstance(CLOUD_LOCK, false))
        return 1;
    setUpQt();
    return runWindow(argc, argv);
}
