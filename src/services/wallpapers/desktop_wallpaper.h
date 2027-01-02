#pragma once

#include <QColor>
#include <QList>
#include <QRect>
#include <QString>

#include <optional>

// The wallpaper styles of Windows
enum class WallpaperFit { Center, Tile, Stretch, Fit, Fill, Span };

// Registry settings that affect the position of the wallpaper
struct WallpaperSettings
{
    WallpaperFit fit = WallpaperFit::Fill;
    // The color of areas not covered by the wallpaper
    QColor background = Qt::black;
    // If the aspect ratio of a landscape picture is larger than this, it is shown across all monitors
    double panoramaThreshold = 2.22;
    // The largest desktop and monitor this PC has ever had. Windows scales down larger pictures. If these values are
    // missing, it doesn't scale them.
    struct Limits
    {
        int desktop = 0;
        int monitor = 0;
    };
    std::optional<Limits> limits;

    static WallpaperSettings read();
};

struct WallpaperMonitor
{
    // The ID used by Windows
    QString id;
    // In pixels, with the same coordinates that Windows uses for the monitor
    QRect area;

    bool operator==(const WallpaperMonitor &) const = default;
};

// The desktop wallpaper. Can be used on any thread with COM.
class DesktopWallpaper
{
public:
    virtual ~DesktopWallpaper() = default;

    // The connected monitors
    virtual QList<WallpaperMonitor> monitors() = 0;
    // Returns the file shown on a monitor, or on all monitors if the ID is empty. Empty if the monitors show different
    // files or a plain color.
    virtual QString shown(const QString &monitor) = 0;
    // Sets the wallpaper of a monitor, or of all monitors if the ID is empty
    virtual bool set(const QString &monitor, const QString &path) = 0;

    static DesktopWallpaper &instance();
    // Replaces the instance in tests
    static void setInstance(DesktopWallpaper *wallpaper);
};
