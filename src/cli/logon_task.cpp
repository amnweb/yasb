#include "cli/logon_task.h"

#include "cli/console.h"
#include "core/background.h"
#include "core/paths.h"
#include "win/system/scheduled_task.h"

#include <QDateTime>

#include <winrt/base.h>

namespace {
const QString NAME = u"YASB Reborn"_s;
}

bool logontask::create()
{
    try {
        winrt::init_apartment();
        win::registerTask({
            .name = NAME,
            .author = u"AmN"_s,
            .description = u"A highly configurable Windows status bar."_s,
            .triggers = uR"(<LogonTrigger>
  <StartBoundary>%1</StartBoundary>
  <Enabled>true</Enabled>
</LogonTrigger>)"_s.arg(QDateTime::currentDateTime().toString(Qt::ISODate)),
            .settings = uR"(<MultipleInstancesPolicy>StopExisting</MultipleInstancesPolicy>
<DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>
<StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>
<StartWhenAvailable>true</StartWhenAvailable>
<IdleSettings>
  <StopOnIdleEnd>true</StopOnIdleEnd>
  <RestartOnIdle>false</RestartOnIdle>
</IdleSettings>
<UseUnifiedSchedulingEngine>true</UseUnifiedSchedulingEngine>
<ExecutionTimeLimit>PT0S</ExecutionTimeLimit>
<Priority>4</Priority>)"_s,
            .program = paths::programDir() + u"/yasb.exe"_s,
        });
    } catch (const background::Failure &failure) {
        console::print(u"Failed to create task YASB Reborn: "_s + failure.text);
        return false;
    }
    console::print(u"Task YASB Reborn created successfully."_s);
    return true;
}

bool logontask::remove()
{
    bool removed = false;
    try {
        winrt::init_apartment();
        removed = win::removeTask(NAME);
    } catch (const background::Failure &) {
    }
    console::print(removed ? u"Task YASB Reborn deleted successfully."_s
                           : u"Failed to delete task YASB Reborn, or it does not exist."_s);
    return removed;
}
