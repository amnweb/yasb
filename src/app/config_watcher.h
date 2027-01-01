#pragma once

#include "win/events/folder_watch.h"

#include <QHash>
#include <QObject>
#include <QStringList>

#include <memory>
#include <vector>

class BarManager;

// Watches config.yaml and all QML files used by the bars. This includes the config folder with its subfolders, and the
// folders of layouts and themes that config.yaml references outside of it.
//
// QFileSystemWatcher is no good for this. It doesn't look into subfolders, and it loses a file when an editor replaces
// it on save. We would have to add every single file and keep that list up to date.
class ConfigWatcher : public QObject
{
    Q_OBJECT

public:
    ConfigWatcher(BarManager *bars, QObject *parent);
    ~ConfigWatcher() override;

private:
    void watch(const QString &folder, bool recursive);
    void watchOutside();
    void changed(const QString &path);
    void fileChanged(const QString &path);

    BarManager *m_bars;
    std::vector<std::unique_ptr<win::FolderWatch>> m_watches;
    QStringList m_outside;
    // Hashes of the file contents. Saving a file can trigger several notifications, or one without a change.
    QHash<QString, QByteArray> m_hashes;
};
