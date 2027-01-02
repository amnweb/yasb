#pragma once

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

class WallpaperChanger;

// Lists the wallpapers in some folders and sets the wallpaper
class WallpaperLibrary : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // Subfolders are included. If it is empty, the Pictures folder is used.
    Q_PROPERTY(QStringList folders MEMBER m_folders NOTIFY foldersChanged)
    // The effect that is played before the wallpaper is changed, or an empty string
    Q_PROPERTY(QString transition MEMBER m_transition NOTIFY transitionChanged)
    // In milliseconds. If it is 0, there is no transition.
    Q_PROPERTY(int transitionDuration MEMBER m_transitionDuration NOTIFY transitionDurationChanged)
    // A list of {path, name} from the last refresh, sorted like in File Explorer
    Q_PROPERTY(QVariantList images READ images NOTIFY imagesChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)

public:
    explicit WallpaperLibrary(QObject *parent = nullptr);
    WallpaperLibrary(WallpaperChanger *changer, QObject *parent);

    QVariantList images() const { return m_images; }
    bool scanning() const { return m_scans > 0; }

    Q_INVOKABLE void refresh();
    // Returns the index of the image that is shown on a screen, or -1
    Q_INVOKABLE int currentIndex(const QString &screenName);
    Q_INVOKABLE int screenCount();
    // These functions return false if the wallpaper can't be set, for example during a transition
    Q_INVOKABLE bool setWallpaper(const QString &path);
    // Sets the wallpaper of a single screen. The first screen is 0.
    Q_INVOKABLE bool setWallpaperOn(const QString &path, int screen);
    // Loads the list again and picks a random image. It never picks the same one twice in a row.
    Q_INVOKABLE void setRandomWallpaper();

Q_SIGNALS:
    void foldersChanged();
    void transitionChanged();
    void transitionDurationChanged();
    void imagesChanged();
    // Emitted when a screen shows a different image
    void currentChanged();
    void scanningChanged();
    // Emitted when the wallpaper has been set and the transition has finished
    void wallpaperSet(const QString &path);

private:
    struct Found;

    void scanned(const Found &found);
    bool set(const QString &path, const QString &monitor);
    void setRandom();

    WallpaperChanger *m_changer;
    QStringList m_folders;
    QString m_transition;
    int m_transitionDuration = 800;
    QVariantList m_images;
    // The index of the image on every screen, by the name of the screen
    QHash<QString, int> m_current;
    int m_scans = 0;
    bool m_wantsRandom = false;
};
