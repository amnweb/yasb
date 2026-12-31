#pragma once

#include "cli/addons.h"
#include "cloud/outside.h"

#include <stop_token>

namespace cli {

// Runs yasbc cloud and returns the exit code. Ctrl+C cancels it.
int runCloud(const Parsed &parsed);
int runCloud(const Parsed &parsed, const cloud::Outside &outside, const Terminal &terminal,
             const std::stop_token &stop);

// The width of a text in terminal columns. Chinese, Japanese, Korean and emoji characters take two columns.
int columnsOf(const QString &text);

} // namespace cli
