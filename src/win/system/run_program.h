#pragma once

#include <QByteArray>
#include <QStringList>

namespace win {

struct ProgramOutput
{
    // -1 if the program could not be started or was ended after the timeout
    int exitCode = -1;
    QByteArray output;
};

// Runs a console program without a window and waits for it, so don't use it on the GUI thread. timeout is in
// milliseconds.
ProgramOutput runProgram(const QString &program, const QStringList &arguments, int timeout);

} // namespace win
