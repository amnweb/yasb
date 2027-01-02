#pragma once

#include <QString>

#include <functional>
#include <memory>

namespace win {

// Watches a folder for changes. changed is called on this thread with the full path of every changed file or folder.
// QFileSystemWatcher doesn't watch subfolders.
class FolderWatch
{
public:
    // Returns null and logs a warning if the folder can't be watched
    static std::unique_ptr<FolderWatch> create(const QString &folder, bool recursive,
                                               std::function<void(const QString &)> changed);
    ~FolderWatch();
    Q_DISABLE_COPY_MOVE(FolderWatch)

    const QString &folder() const { return m_folder; }

private:
    struct Native;

    FolderWatch(const QString &folder, bool recursive, std::function<void(const QString &)> changed);
    bool listen();
    void read();
    void close();

    QString m_folder;
    bool m_recursive;
    std::function<void(const QString &)> m_changed;
    std::unique_ptr<Native> m_native;
};

} // namespace win
