#include "addons/config_swap.h"

#include "core/background.h"
#include "core/files.h"
#include "core/folder_swap.h"
#include "core/paths.h"
#include "core/zip_file.h"

#include <QDateTime>
#include <QDir>

namespace {

// Files that are never replaced: the user's keys, their Git repository and YASB's log
bool stays(const QString &name)
{
    return name.compare(".env"_L1, Qt::CaseInsensitive) == 0 || name.compare(".git"_L1, Qt::CaseInsensitive) == 0
           || name.startsWith(QFileInfo(paths::logFile()).fileName(), Qt::CaseInsensitive);
}

} // namespace

QString addons::replaceConfig(const QMap<QString, QByteArray> &files, const QString &backupId, const BarProcess &bar)
{
    const QString config = paths::configDir();
    const QString backup = u"%1-backups/backup_%2_%3.zip"_s.arg(
        config, backupId, QDateTime::currentDateTime().toString(u"yyyy-MM-dd_HHmmss"_s));
    FolderSwap swap(config, stays);
    for (auto file = files.begin(); file != files.end(); ++file)
        files::write(swap.fresh() + u'/' + file.key(), file.value());

    const StoppedBar stopped(bar);
    swap.check();
    QDir().mkpath(QFileInfo(backup).path());
    QList<zip::Source> old;
    for (const QString &name : files::in(config)) {
        if (!stays(name.section(u'/', 0, 0)))
            old.append({name, config + u'/' + name});
    }
    zip::pack(old, backup);
    swap.run(backup);
    return QDir::toNativeSeparators(backup);
}
