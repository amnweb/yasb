#include "cloud/operations.h"

#include "cloud/auto_backup.h"
#include "cloud/cloud_settings.h"
#include "cloud/config_files.h"
#include "cloud/encryption.h"
#include "core/files.h"
#include "core/folder_swap.h"
#include "core/paths.h"
#include "core/version.h"
#include "core/zip_file.h"

#include <QDateTime>
#include <QDir>
#include <QLockFile>
#include <QSysInfo>
#include <QTemporaryDir>

using background::Failure;

namespace {

constexpr int SAFETY_COPIES = 5;

// Locks the config during a backup or restore, also for other processes. Otherwise a backup could contain a
// half-restored config.
class ConfigLock
{
public:
    ConfigLock()
    {
        // Backups can take a long time, so the lock never counts as stale. Windows releases it when the process ends.
        m_file.setStaleLockTime(std::chrono::milliseconds::zero());
        if (!m_file.tryLock())
            throw Failure{u"Something else is still running. Wait for it to finish and try again."_s};
        // Delete files left behind by a process that was killed
        files::remove(folder());
        QDir().mkpath(folder());
    }
    ~ConfigLock() { files::remove(folder()); }
    Q_DISABLE_COPY_MOVE(ConfigLock)

    // A temporary folder that only the owner of the lock may use
    QString folder() const { return cloud::dataPath(u"tmp"_s); }

private:
    QLockFile m_file{cloud::dataPath(u"cloud.lock"_s)};
};

// Downloads and decrypts a backup. Returns the path of the ZIP file in the folder.
QString fetch(cloud::Api &api, const QString &id, const QString &folder)
{
    const QString encrypted = folder + u"/backup.ysb"_s, archive = folder + u"/backup.zip"_s;
    api.download(id, encrypted);
    cloud::decryptFile(encrypted, archive, api.session().credentials().masterKey, api.stop());
    return archive;
}

bool stays(const QString &name)
{
    return name.compare(".git"_L1, Qt::CaseInsensitive) == 0;
}

// Saves all files that a restore replaces as a ZIP file, including the ones a normal backup leaves out
QString saveConfig(const std::stop_token &stop)
{
    const QDir folder(cloud::dataPath(u"safety"_s));
    folder.mkpath(u"."_s);
    const QString archive = folder.filePath(
        u"config-%1.zip"_s.arg(QDateTime::currentDateTime().toString(u"yyyyMMdd-HHmmss"_s)));
    QList<zip::Source> sources;
    for (const QString &name : files::in(paths::configDir())) {
        if (!stays(name.section(u'/', 0, 0)))
            sources.append({name, paths::configDir() + u'/' + name});
    }
    zip::pack(sources, archive, stop);
    // Sorted from newest to oldest
    for (const QString &name :
         folder.entryList({u"config-*.zip"_s}, QDir::Files, QDir::Name | QDir::Reversed).mid(SAFETY_COPIES))
        QFile::remove(folder.filePath(name));
    return archive;
}

} // namespace

QString cloud::deviceName()
{
    return QSysInfo::machineHostName();
}

QString cloud::backUp(Api &api, const QString &note, qint64 mostBytes, const Status &status)
{
    const ConfigLock lock;
    status(u"Backing up..."_s);
    const QList<ConfigFile> config = configFiles(Settings::load().exclude);
    // The upload is always smaller than the files, so the server accepts everything that passes this check
    if (const qint64 size = sizeOf(config); mostBytes != UNLIMITED && size > mostBytes)
        throw Failure{u"This backup is %1, your plan allows %2."_s.arg(sizeText(size), sizeText(mostBytes))};
    QList<zip::Source> sources;
    for (const ConfigFile &file : config)
        sources.append({file.name, file.path});
    const QString archive = lock.folder() + u"/backup.zip"_s, encrypted = lock.folder() + u"/backup.ysb"_s;
    zip::pack(sources, archive, api.stop());
    const Encrypted file = encryptFile(archive, encrypted, api.session().credentials().masterKey, api.stop());
    QFile::remove(archive);

    const QString label = note.trimmed().left(LONGEST_NOTE);
    const QString id = api.begin({{u"size_bytes"_s, file.size},
                                  {u"sha256"_s, file.sha256},
                                  {u"file_count"_s, config.size()},
                                  {u"note"_s, label.isEmpty() ? deviceName() : label},
                                  {u"device_name"_s, deviceName()},
                                  {u"app_version"_s, QLatin1StringView(yasb::VERSION)}});
    status(u"Uploading..."_s);
    api.upload(id, encrypted);
    rememberBackedUp(config);
    return id;
}

cloud::Restored cloud::restore(Api &api, const QString &id, const BarProcess &bar, const Status &status)
{
    const ConfigLock lock;
    status(u"Downloading..."_s);
    const QString archive = fetch(api, id, lock.folder());
    status(u"Restoring..."_s);
    FolderSwap swap(paths::configDir(), stays);
    zip::unpack(archive, swap.fresh(), api.stop());
    Restored restored{int(files::in(swap.fresh()).size())};

    StoppedBar stopped(bar);
    // Check this before creating the safety copy, because a new copy can delete the oldest one
    swap.check();
    swap.run(saveConfig(api.stop()));
    try {
        // Mark the restored files as backed up, or the next check would upload them again
        rememberBackedUp(configFiles(Settings::load().exclude));
    } catch (const Failure &failure) {
        qWarning().noquote() << "Could not note the restore -" << failure.text;
    }
    restored.barRuns = stopped.startAgain();
    return restored;
}

QString cloud::saveCopy(Api &api, const Backup &backup, const QString &folder, const Status &status)
{
    // This doesn't change the config, so it uses a temporary folder and doesn't need the lock
    const QTemporaryDir temporary;
    if (!temporary.isValid())
        throw Failure{temporary.errorString()};
    status(u"Downloading..."_s);
    const QString archive = fetch(api, backup.id, temporary.path());
    status(u"Saving..."_s);
    const QString target = folder + u'/' + backup.folderName();
    zip::unpack(archive, target, api.stop());
    return QDir::toNativeSeparators(target);
}
