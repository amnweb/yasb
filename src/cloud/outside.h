#pragma once

#include "app/bar_process.h"
#include "cloud/session.h"
#include "win/shell/shell.h"
#include "win/shell/toast.h"

namespace cloud {

// Creates or removes the task that runs yasb_cloud.exe --auto-backup every 5 minutes. Throws background::Failure.
void setSchedule(bool on);

// Everything YASB Cloud needs from the system, so that tests can replace it
struct Outside
{
    Server server = {};
    BarProcess bar = BarProcess::yasb();
    std::function<void(bool on)> setSchedule = cloud::setSchedule;
    std::function<void(const win::Toast &)> showToast = win::showToast;
    // Opens a website or folder
    std::function<void(const QString &target)> open = [](const QString &target) { win::shellOpen(target); };
};

} // namespace cloud
