#pragma once

namespace addons {

// The settings of the Addons window, which are also used by yasbc and YASB
struct Settings
{
    bool countInstalls = true;
    bool checkUpdates = true;
    // Whether the user knows that installs are counted
    bool noticeSeen = false;

    bool operator==(const Settings &) const = default;

    // Settings that are missing or can't be read get their default value
    static Settings load();
    bool save() const;
};

} // namespace addons
