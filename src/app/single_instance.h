#pragma once

#include <QString>

// Names of the locks for acquireSingleInstance()
inline constexpr char BAR_LOCK[] = "yasb_reborn";
inline constexpr char ADDONS_LOCK[] = "yasb_addons";
inline constexpr char CLOUD_LOCK[] = "yasb_cloud";

// Makes sure that only one instance of a program is running. If wait is true, this waits for the previous instance to
// exit, which is needed for a restart. The lock is only released by Windows when the process ends. Otherwise the new
// YASB would start while the old one is still closing.
bool acquireSingleInstance(const char *lock, bool wait);
