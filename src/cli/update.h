#pragma once

#include "app/bar_process.h"
#include "cli/addons.h"
#include "updater/outside.h"

#include <stop_token>

namespace cli {

// Run yasbc update and yasbc set-channel and return the exit code
int runUpdate(const Parsed &parsed);
int runUpdate(const Parsed &parsed, const updater::Outside &outside, const BarProcess &bar, const Terminal &terminal,
              const std::stop_token &stop);

} // namespace cli
