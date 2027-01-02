#include "win/system/scheduled_task.h"

#include "core/background.h"
#include "win/system/process.h"
#include "win/text.h"

#include <QDir>
#include <QFileInfo>

#include <comdef.h>
#include <taskschd.h>
#include <winrt/base.h>

namespace {

winrt::com_ptr<ITaskService> connect()
{
    auto service = winrt::create_instance<ITaskService>(CLSID_TaskScheduler);
    winrt::check_hresult(service->Connect({}, {}, {}, {}));
    return service;
}

winrt::com_ptr<ITaskFolder> rootFolder(const winrt::com_ptr<ITaskService> &service)
{
    winrt::com_ptr<ITaskFolder> folder;
    winrt::check_hresult(service->GetFolder(_bstr_t(L"\\"), folder.put()));
    return folder;
}

QString definition(const win::ScheduledTask &task)
{
    return uR"(<?xml version="1.0" encoding="UTF-16"?>
<Task version="1.4" xmlns="http://schemas.microsoft.com/windows/2004/02/mit/task">
  <RegistrationInfo><Author>%1</Author><Description>%2</Description></RegistrationInfo>
  <Triggers>%3</Triggers>
  <Principals>
    <Principal id="Author">
      <UserId>%4</UserId>
      <LogonType>InteractiveToken</LogonType>
      <RunLevel>LeastPrivilege</RunLevel>
    </Principal>
  </Principals>
  <Settings>%5</Settings>
  <Actions Context="Author">
    <Exec>
      <Command>%6</Command>
      <Arguments>%7</Arguments>
      <WorkingDirectory>%8</WorkingDirectory>
    </Exec>
  </Actions>
</Task>)"_s.arg(task.author.toHtmlEscaped(), task.description.toHtmlEscaped(), task.triggers, win::userSid(),
                task.settings, QDir::toNativeSeparators(task.program).toHtmlEscaped(), task.arguments.toHtmlEscaped(),
                QDir::toNativeSeparators(QFileInfo(task.program).path()).toHtmlEscaped());
}

background::Failure failure(const winrt::hresult_error &error)
{
    return {win::text(error.message()).trimmed()};
}

} // namespace

void win::registerTask(const ScheduledTask &task)
{
    try {
        winrt::com_ptr<IRegisteredTask> registered;
        winrt::check_hresult(rootFolder(connect())->RegisterTask(
            _bstr_t(wide(task.name)), _bstr_t(wide(definition(task))), TASK_CREATE_OR_UPDATE, _variant_t(),
            _variant_t(), TASK_LOGON_INTERACTIVE_TOKEN, _variant_t(), registered.put()));
    } catch (const winrt::hresult_error &error) {
        throw failure(error);
    }
}

bool win::removeTask(const QString &name)
{
    try {
        winrt::check_hresult(rootFolder(connect())->DeleteTask(_bstr_t(wide(name)), 0));
        return true;
    } catch (const winrt::hresult_error &error) {
        if (error.code() == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND))
            return false;
        throw failure(error);
    }
}
