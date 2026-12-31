#include "services/media/media_app.h"

#include "services/windows/installed_app.h"
#include "win/system/process.h"

#include <QFileInfo>

namespace {

// Creates a readable name from the ID if Windows has no name for it
QString nameFromId(const QString &id)
{
    if (isProgramId(id))
        return QFileInfo(id).completeBaseName();
    if (id.contains(u'!'))
        return id.section(u'!', -1);
    return id.section(u'.', -1).replace(u'-', u' ').replace(u'_', u' ');
}

} // namespace

MediaApp mediaApp(const QString &id)
{
    MediaApp app{.id = id, .name = win::packagedAppName(id)};
    DWORD process = 0;
    if (isProgramId(id)) {
        app.process = QFileInfo(id).fileName();
        for (const win::RunningProcess &running : win::runningProcesses()) {
            if (running.program.compare(app.process, Qt::CaseInsensitive) == 0) {
                process = running.id;
                break;
            }
        }
    } else {
        process = processOfApp(id);
        app.process = appProgram(process);
        // Check this before the name of the program, because for an installed website that is the browser
        const ShellApp shell(id);
        if (app.name.isEmpty())
            app.name = shell.name;
        if (app.process.isEmpty())
            app.process = shell.program;
    }
    if (app.name.isEmpty())
        app.name = win::processAppName(process);
    if (app.name.isEmpty())
        app.name = nameFromId(app.process.isEmpty() ? id : app.process);
    return app;
}

void openMediaApp(const MediaApp &app)
{
    showAppWindow(app.id, app.process);
}
