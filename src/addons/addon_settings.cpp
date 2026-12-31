#include "addons/addon_settings.h"

#include "core/json_file.h"

namespace {

QString file()
{
    return paths::appData(u"addons/settings.json"_s);
}

} // namespace

addons::Settings addons::Settings::load()
{
    const QJsonObject saved = readJson(file());
    Settings settings;
    settings.countInstalls = saved[u"count_installs"_s].toBool(settings.countInstalls);
    settings.checkUpdates = saved[u"check_updates"_s].toBool(settings.checkUpdates);
    settings.noticeSeen = saved[u"notice_seen"_s].toBool(settings.noticeSeen);
    return settings;
}

bool addons::Settings::save() const
{
    return writeJson(file(), QJsonObject{{u"count_installs"_s, countInstalls},
                                         {u"check_updates"_s, checkUpdates},
                                         {u"notice_seen"_s, noticeSeen}});
}
