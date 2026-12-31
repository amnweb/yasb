#pragma once

#include "core/version.h"

#include <QString>

namespace settings {

#if defined(_M_ARM64)
inline constexpr char ARCHITECTURE[] = "ARM64";
#else
inline constexpr char ARCHITECTURE[] = "x64";
#endif

inline constexpr char APP_NAME[] = "YASB";
inline constexpr char BAR_TITLE[] = "YasbBar";
inline constexpr char APP_ID[] = "YASB.YetAnotherStatusBar";

// The COM class that is called when the user clicks a notification. The installer registers it.
inline constexpr char TOAST_ACTIVATOR[] = "24B95123-2CD6-414B-9C51-3ED187712BFC";

inline constexpr char GITHUB_URL[] = "https://github.com/amnweb/yasb";
inline constexpr char WEBSITE_URL[] = "https://yasb.dev";
inline constexpr char ADDONS_URL[] = "https://github.com/amnweb/yasb-addons";
// YASB's mirror of the addons repository. It also provides the install counts.
inline constexpr char ADDONS_MIRROR[] = "https://api.yasb.dev/addons";
inline constexpr char CLOUD_URL[] = "https://cloud.yasb.dev";
inline constexpr char CLOUD_API_URL[] = "https://cloud-api.yasb.dev";

// https://docs.yasb.dev/latest, or /preview for builds that are not stable
QString docsUrl();

} // namespace settings
