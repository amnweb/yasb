#pragma once

namespace desktopscheck {

// Tests the virtual desktop functions. Microsoft changes these interfaces between Windows versions, so they can't all
// be tested by us. This calls every function YASB uses and prints the result. If full is set, it creates its own
// desktop and window for that and restores the desktops at the end. Returns the exit code.
int run(bool full);

} // namespace desktopscheck
