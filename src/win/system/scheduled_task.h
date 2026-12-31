#pragma once

#include <QString>

// Tasks in the Windows Task Scheduler for the current user. The functions throw background::Failure.
namespace win {

struct ScheduledTask
{
    QString name;
    QString author;
    QString description;
    // Both are XML in the format of the Task Scheduler, which is shorter than setting every option with COM
    QString triggers;
    QString settings;
    QString program;
    QString arguments = {};
};
// Replaces a task with the same name
void registerTask(const ScheduledTask &task);

// Returns whether the task existed
bool removeTask(const QString &name);

} // namespace win
