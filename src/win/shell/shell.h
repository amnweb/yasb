#pragma once

#include "win/windows.h"

#include <QString>

namespace win {

// Opens a file, folder, program or URL without waiting for it. directory is the working directory and can be empty.
void shellOpen(const QString &target, const QString &parameters = {}, const QString &directory = {});
// Like shellOpen, but blocks until it has opened. For command line tools that exit right after.
void shellOpenAndWait(const QString &target);
// Runs a program without a visible window
void shellOpenHidden(const QString &program, const QString &parameters);
// Opens the folder in Explorer and selects the file
void showInExplorer(const QString &path);
// Windows shows a UAC prompt
void runAsAdmin(const QString &program, const QString &parameters = {});
// Windows asks for the name and password of the other user
void runAsOtherUser(const QString &program, const QString &parameters = {});

// The arguments of this process without the program name. argv only contains characters of the ANSI code page.
QStringList programArguments();

// Joins arguments to a command line with the required quotes
QString joinArguments(const QStringList &arguments);

// Replaces %NAME% with the value of the environment variable
QString expandEnvironment(const QString &text);

// Starts YASB with Windows through the Run key of the current user
namespace autostart {
bool isEnabled();
bool enable(const QString &program);
bool disable();
} // namespace autostart

} // namespace win
