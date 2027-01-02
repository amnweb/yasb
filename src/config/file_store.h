#pragma once

#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>

// Reads and writes text files from QML. Paths can be file URLs and can contain ~ or environment variables. Relative
// paths start at the config folder.
class FileStore : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    // Returns the full path, or an empty string for an empty path
    Q_INVOKABLE QString resolve(const QString &path) const;
    // Returns the path of a file in the data folder. folder is a DataFolder, and the data folder belongs to the QML
    // file that contains it. Returns an empty string if there is no data folder or if the path is outside of it.
    Q_INVOKABLE QString dataPath(QObject *folder, const QString &name) const;
    Q_INVOKABLE bool exists(const QString &path) const;
    // Returns the content of the file, or an empty string if it can't be read
    Q_INVOKABLE QString read(const QString &path) const;
    // Writes the file completely or not at all. Creates missing folders. Returns false on failure.
    Q_INVOKABLE bool write(const QString &path, const QString &text) const;

    // The data folder of a QML file, relative to %LOCALAPPDATA%\YASB\data. Empty for files outside of the config
    // folder.
    static QString dataFolder(const QString &file);
};
