#include "services/updates/update_tools.h"

#include "services/updates/scoop.h"
#include "services/updates/windows_update.h"
#include "services/updates/winget.h"

using namespace std::chrono_literals;

namespace {

QList<updates::Tool> &all()
{
    static QList<updates::Tool> tools{
        {u"windows"_s, u"Windows Update"_s, 70s, windowsupdate::check},
        {u"winget"_s, u"Winget"_s, 60s, winget::check, winget::install},
        {u"scoop"_s, u"Scoop"_s, 65s, scoop::check, scoop::install},
    };
    return tools;
}

} // namespace

const QList<updates::Tool> &updates::tools()
{
    return all();
}

void updates::setTools(const QList<Tool> &tools)
{
    all() = tools;
}
