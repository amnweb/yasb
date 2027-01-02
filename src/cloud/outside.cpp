#include "cloud/outside.h"

#include "core/background.h"
#include "core/paths.h"
#include "win/system/scheduled_task.h"

#include <QDateTime>
#include <QFileInfo>

namespace {
const QString TASK = u"YASB Cloud Automatic Backup"_s;
}

void cloud::setSchedule(bool on)
{
    if (!on) {
        win::removeTask(TASK);
        return;
    }
    const QString program = paths::programDir() + u"/yasb_cloud.exe"_s;
    // Check this now, because a scheduled task fails without telling anyone
    if (!QFileInfo::exists(program))
        throw background::Failure{u"yasb_cloud.exe is missing."_s};
    win::registerTask({
        .name = TASK,
        .author = u"YASB Cloud"_s,
        .description = u"Backs up the YASB configuration when it changes."_s,
        .triggers = uR"(<TimeTrigger>
  <Repetition><Interval>PT5M</Interval><StopAtDurationEnd>false</StopAtDurationEnd></Repetition>
  <StartBoundary>%1</StartBoundary>
  <Enabled>true</Enabled>
</TimeTrigger>)"_s.arg(QDateTime::currentDateTime().toString(Qt::ISODate)),
        // Skip a check if the previous one is still uploading
        .settings = uR"(<MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>
<DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>
<StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>
<StartWhenAvailable>true</StartWhenAvailable>
<ExecutionTimeLimit>PT1H</ExecutionTimeLimit>)"_s,
        .program = program,
        .arguments = u"--auto-backup"_s,
    });
}
