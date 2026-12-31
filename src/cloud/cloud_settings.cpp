#include "cloud/cloud_settings.h"

#include "cloud/session.h"
#include "core/json_file.h"
#include "core/log.h"

#include <QLoggingCategory>

namespace {

constexpr int VERSION = 1, LONGEST_RULE = 200;

QString file()
{
    return cloud::dataPath(u"settings.json"_s);
}

// Clean up the list, because the user can edit the file by hand
QStringList cleaned(const QStringList &rules)
{
    QStringList clean;
    for (const QString &rule : rules) {
        const QString text = rule.trimmed();
        if (!text.isEmpty() && text.size() <= LONGEST_RULE && !clean.contains(text) && clean.size() < cloud::MOST_RULES)
            clean.append(text);
    }
    return clean;
}

} // namespace

cloud::Settings cloud::Settings::load()
{
    const QJsonObject data = readJson(file());
    QStringList rules;
    for (const QJsonValue rule : data[u"exclude"_s].toArray())
        rules.append(rule.toString());
    return {.exclude = cleaned(rules),
            .autoBackup = data[u"auto_backup"_s][u"enabled"_s].toBool(),
            .detailedLog = data[u"debug_logging"_s].toBool()};
}

bool cloud::Settings::save() const
{
    return writeJson(file(), QJsonObject{{u"version"_s, VERSION},
                                         {u"exclude"_s, QJsonArray::fromStringList(cleaned(exclude))},
                                         {u"auto_backup"_s, QJsonObject{{u"enabled"_s, autoBackup}}},
                                         {u"debug_logging"_s, detailedLog}});
}

void cloud::startLog(const QString &name, bool alsoToConsole)
{
    setDetailedLog(Settings::load().detailedLog);
    logging::start(dataPath(name), u"YASB Cloud"_s, alsoToConsole);
}

void cloud::setDetailedLog(bool on)
{
    QLoggingCategory::setFilterRules(on ? u"default.debug=true"_s : u"*.info=false\n*.debug=false"_s);
}
