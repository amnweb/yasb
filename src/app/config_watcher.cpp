#include "app/config_watcher.h"

#include "bar/bar_manager.h"
#include "core/paths.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirListing>
#include <QFile>

namespace {

// Returns an empty hash if the file can't be read, for example because it was deleted
QByteArray contentHash(const QString &path)
{
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Md5);
    return file.open(QIODevice::ReadOnly) && hash.addData(&file) ? hash.result() : QByteArray();
}

} // namespace

ConfigWatcher::ConfigWatcher(BarManager *bars, QObject *parent)
    : QObject(parent)
    , m_bars(bars)
{
    m_hashes.insert(paths::key(paths::configFile()), contentHash(paths::configFile()));
    watch(paths::configDir(), true);
    watchOutside();
    connect(bars, &BarManager::configApplied, this, &ConfigWatcher::watchOutside, Qt::QueuedConnection);
}

ConfigWatcher::~ConfigWatcher() = default;

void ConfigWatcher::watch(const QString &folder, bool recursive)
{
    if (auto watch = win::FolderWatch::create(folder, recursive, [this](const QString &path) { changed(path); }))
        m_watches.push_back(std::move(watch));
}

void ConfigWatcher::watchOutside()
{
    QStringList folders;
    for (const QString &file : m_bars->namedFiles()) {
        const QString folder = QFileInfo(file).path();
        if (QFileInfo(folder).isDir() && !paths::isInside(folder, paths::configDir()) && !folders.contains(folder))
            folders.append(folder);
    }
    folders.sort();
    if (folders == m_outside && !m_watches.empty())
        return;
    m_outside = folders;
    std::erase_if(m_watches, [](const auto &watch) { return watch->folder() != paths::configDir(); });
    for (const QString &folder : std::as_const(folders))
        watch(folder, false);
    QStringList watched;
    for (const auto &watch : m_watches)
        watched.append(QDir::toNativeSeparators(watch->folder()));
    qInfo().noquote() << "Watching for changes:" << watched.join(u", "_s);
}

void ConfigWatcher::changed(const QString &path)
{
    if (!QFileInfo(path).isDir()) {
        fileChanged(path);
        return;
    }
    // If a folder was moved here or there were too many changes at once, Windows only reports the folder. In that case
    // only check the files YASB uses.
    QStringList files = m_bars->namedFiles() + QStringList{paths::configFile()};
    const QString widgets = paths::widgetsDir();
    const QString root = paths::isInside(widgets, path) ? widgets : paths::isInside(path, widgets) ? path : QString();
    if (!root.isEmpty() && QFileInfo(root).isDir()) {
        using Flag = QDirListing::IteratorFlag;
        for (const auto &entry : QDirListing(root, {u"*.qml"_s}, Flag::FilesOnly | Flag::Recursive))
            files.append(entry.filePath());
    }
    files.removeDuplicates();
    for (const QString &file : std::as_const(files)) {
        if (paths::isInside(file, path) && QFileInfo(file).isFile())
            fileChanged(file);
    }
}

void ConfigWatcher::fileChanged(const QString &path)
{
    const QString key = paths::key(path);
    const bool isConfig = key == paths::key(paths::configFile());
    // Ignore QML files that no bar uses, for example backups
    if (!isConfig && !(path.endsWith(u".qml"_s, Qt::CaseInsensitive) && m_bars->usesFile(path)))
        return;
    const QByteArray hash = contentHash(path);
    if ((isConfig && hash.isEmpty()) || (m_hashes.contains(key) && m_hashes.value(key) == hash))
        return;
    m_hashes.insert(key, hash);
    if (isConfig)
        m_bars->reloadConfig();
    else
        m_bars->fileChanged(path);
}
