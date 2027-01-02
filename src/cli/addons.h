#pragma once

#include "cli/table.h"

#include <functional>
#include <memory>

namespace addons {
class Installer;
}

namespace cli {

struct Terminal
{
    std::function<void(const QString &)> print;
    std::function<QString(const QString &question)> ask;
    bool colored = false;
    // Overwrites the current line. Not set for programs that don't show progress.
    std::function<void(const QString &text, bool isLast)> showProgress = {};
};

// Runs yasbc addons and returns the exit code
int runAddons(const Parsed &parsed);
int runAddons(const Parsed &parsed, addons::Installer &installer, const Terminal &terminal);

} // namespace cli
