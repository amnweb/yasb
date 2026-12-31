#pragma once

#include <QString>

#include <stop_token>

// The terminal, file or pipe that yasbc writes to
namespace console {

void print(const QString &text);
void printError(const QString &text);
// Whether the output supports colors
bool isColored(bool errors = false);
// Overwrites the current line. The last call ends the line.
void showProgress(const QString &text, bool isLast = false);
// Reads a line from the user, without the line break. Returns a null string after Ctrl+C.
QString ask(const QString &question);

// After this call, Ctrl+C requests a stop through the token instead of ending the program
std::stop_token stopOnInterrupt();

} // namespace console
