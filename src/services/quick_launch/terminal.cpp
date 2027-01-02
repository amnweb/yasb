#include "services/quick_launch/terminal.h"

#include "win/shell/shell.h"

#include <QStandardPaths>

void runInTerminal(const QStringList &command, const QString &title, bool asAdmin)
{
    QString program = u"wt.exe"_s;
    QStringList arguments;
    if (QStandardPaths::findExecutable(program).isEmpty()) {
        program = u"cmd.exe"_s;
        arguments = {u"/k"_s};
    } else {
        arguments = {u"new-tab"_s};
        if (!title.isEmpty())
            arguments << u"--title"_s << title;
        arguments << u"--"_s;
    }
    const QString line = win::joinArguments(arguments + command);
    asAdmin ? win::runAsAdmin(program, line) : win::shellOpen(program, line);
}
