#include "services/updates/scoop.h"

#include "core/background.h"
#include "services/updates/update_terminal.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

using namespace std::chrono_literals;

QString scoop::program()
{
    // Also find Scoop if it was installed after YASB was started and isn't in the PATH of this process
    const QString folder = qEnvironmentVariable("SCOOP", QDir::homePath() + u"/scoop"_s) + u"/shims"_s;
    for (const QString &path : {QStandardPaths::findExecutable(u"scoop.cmd"_s), folder + u"/scoop.cmd"_s}) {
        // The PowerShell version of the command returns objects instead of text
        const QString script = path.chopped(std::min<qsizetype>(4, path.size())) + u".ps1"_s;
        if (!path.isEmpty() && QFileInfo::exists(script))
            return QDir::toNativeSeparators(script);
    }
    return {};
}

updates::Found scoop::check()
{
    const QString scoop = program();
    if (scoop.isEmpty())
        return {.installed = false};
    // Discard messages for the user. Write-Host uses stream 6. Without --local, status would download all buckets again
    // after update.
    const QByteArray json = terminal::output(
        u"& %1 update *> $null; ConvertTo-Json -Compress @(& %1 status --local 6> $null)"_s.arg(
            terminal::quoted(scoop)),
        2min);
    if (!QJsonDocument::fromJson(json).isArray())
        throw background::Failure{u"Scoop did not list the updates."_s};
    return {.updates = updatesIn(json)};
}

QList<updates::Update> scoop::updatesIn(const QByteArray &json)
{
    QList<updates::Update> found;
    for (const QJsonValue app : QJsonDocument::fromJson(json).array()) {
        const QString name = app[u"Name"_s].toString(), version = app[u"Latest Version"_s].toString(),
                      info = app[u"Info"_s].toString();
        // The list also contains apps with other problems that have no new version
        if (name.isEmpty() || version.isEmpty() || info.contains(u"held"_s, Qt::CaseInsensitive))
            continue;
        found.append({.id = name,
                      .name = name,
                      .installedVersion = app[u"Installed Version"_s].toString(),
                      .availableVersion = version,
                      .details = {{u"info"_s, info}}});
    }
    return found;
}

void scoop::install(const QStringList &ids)
{
    QStringList commands;
    for (const QString &app : ids) {
        commands.append(u"Write-Host %1 -ForegroundColor Cyan"_s.arg(terminal::quoted(u">> Updating "_s + app)));
        commands.append(u"& %1 update %2"_s.arg(terminal::quoted(program()), terminal::quoted(app)));
    }
    terminal::run(u"YASB: Scoop updates"_s, commands);
}
