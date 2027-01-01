#pragma once

#include <QObject>
#include <QSize>
#include <QTimer>
#include <QUrl>
#include <QtQmlIntegration/qqmlintegration.h>

// A thumbnail of a wallpaper as a file for QML. It is created in the background and stored in the cache.
class WallpaperThumbnail : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString path MEMBER m_path NOTIFY pathChanged)
    // In pixels
    Q_PROPERTY(QSize size MEMBER m_size NOTIFY sizeChanged)
    // Empty until the thumbnail has been created
    Q_PROPERTY(QUrl source READ source NOTIFY sourceChanged)

public:
    explicit WallpaperThumbnail(QObject *parent = nullptr);

    QUrl source() const { return m_source; }

Q_SIGNALS:
    void pathChanged();
    void sizeChanged();
    void sourceChanged();

private:
    void update();
    void show(const QString &file);

    QString m_path;
    QSize m_size;
    QUrl m_source;
    // Combines the updates, because QML sets the path and size one after another
    QTimer m_update;
};
