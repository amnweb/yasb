#pragma once

#include <QString>

namespace lifecycle {

// Command line argument for the new process after a restart. It then waits until the old one has exited.
inline constexpr char RESTART_WAIT[] = "--restart-wait";

// Both log the reason and exit YASB when control returns to the event loop
void restart(const QString &reason);
void exit(const QString &reason);

} // namespace lifecycle
