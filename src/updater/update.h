#pragma once

#include "updater/outside.h"

#include <optional>
#include <stop_token>

// Finds and installs new versions of YASB. These functions block, so use them on background threads and in yasbc. They
// throw background::Failure, or background::Cancelled if a stop is requested.
namespace updater {

// False for builds of a pull request and if YASB wasn't installed with the installer
bool canUpdate(const Outside &outside);
// The reason for the user why updates aren't possible
QString whyNot(const Outside &outside);

// Returns the latest release of a channel
Release newestRelease(const Outside &outside, const QString &channel, const std::stop_token &stop = {});
// Returns the latest release of the current channel if it is newer than this build
std::optional<Release> findUpdate(const Outside &outside, const std::stop_token &stop = {});

// The progress in percent, or -1 if the size is unknown
using Progress = std::function<void(int percent)>;

// Returns the path of the downloaded installer
QString download(const Release &release, const Progress &progress, const std::stop_token &stop = {});

} // namespace updater
