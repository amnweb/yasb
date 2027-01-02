#pragma once

#include "core/paths.h"
#include "updater/release.h"
#include "win/shell/toast.h"

#include <chrono>
#include <functional>

namespace updater {

// Closes all other YASB programs in the folder, so that the installer can replace their files. Programs get some time
// to finish, for example a restore or the install of an addon. Throws background::Failure if one of them is still open
// after patience.
void closeOtherPrograms(const QString &folder, std::chrono::milliseconds patience);

// Starts the installer. It runs independently of this program and starts YASB at the end. Throws background::Failure.
void startInstaller(const QString &installer);

// The command line for cmd.exe that startInstaller uses
QString installCommand(const QString &installer, const QString &yasb, const QString &msiexec);

// Everything the updater needs from the system and the internet, so that tests can replace it
struct Outside
{
    Build build = Build::current();
    // Whether YASB was installed with the installer, which is needed for updates
    std::function<bool()> isInstalled = [] { return paths::isInstalled() && win::isAppRegistered(); };
    QString releases = u"https://api.github.com/repos/amnweb/yasb/releases"_s;
    // YASB's mirror of the release data, used if GitHub doesn't respond
    QString mirror = u"https://api.yasb.dev/github-meta.json"_s;
    // Installers are only downloaded from this address
    QString downloads = u"https://github.com/amnweb/yasb/releases/download/"_s;
    std::chrono::milliseconds patience = std::chrono::seconds(15);
    std::function<void()> closePrograms = [] { closeOtherPrograms(paths::programDir(), std::chrono::seconds(15)); };
    std::function<void(const QString &installer)> install = startInstaller;
    std::function<void(const win::Toast &)> showToast = win::showToast;
};

} // namespace updater
