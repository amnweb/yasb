#pragma once

#include <QString>

#include <optional>

// Rates how well a query matches a name. Higher is better. Returns nothing if it doesn't match.
//   6  all initials, for example vsc for Visual Studio Code
//   5  the first initials
//   4  the start of the name
//   3  the start of a word
//   2  any part of the name
//   1  the letters in the same order
// An empty query returns 0.
std::optional<int> fuzzyScore(const QString &query, const QString &name);

// Converts WindowsTerminal to Windows Terminal, but keeps VLC
QString splitCamelCase(const QString &name);
