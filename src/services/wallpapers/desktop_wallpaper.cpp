#include "services/wallpapers/desktop_wallpaper.h"

#include "core/background.h"
#include "win/text.h"

#include <QDir>
#include <QSettings>

#include <shobjidl_core.h>
#include <winrt/base.h>

namespace {

winrt::com_ptr<IDesktopWallpaper> desktop()
{
    return winrt::create_instance<IDesktopWallpaper>(CLSID_DesktopWallpaper, CLSCTX_ALL);
}

class WindowsWallpaper : public DesktopWallpaper
{
public:
    QList<WallpaperMonitor> monitors() override
    {
        QList<WallpaperMonitor> monitors;
        try {
            const auto wallpaper = desktop();
            UINT count = 0;
            winrt::check_hresult(wallpaper->GetMonitorDevicePathCount(&count));
            for (UINT index = 0; index < count; ++index) {
                wchar_t *path = nullptr;
                winrt::check_hresult(wallpaper->GetMonitorDevicePathAt(index, &path));
                const QString id = win::takeText(path);
                RECT area{};
                // Returns S_FALSE for a monitor that isn't connected but still has a wallpaper
                if (wallpaper->GetMonitorRECT(win::wide(id), &area) == S_OK)
                    monitors.append({id, QRect(area.left, area.top, area.right - area.left, area.bottom - area.top)});
            }
        } catch (...) {
            background::caught(u"Could not list the monitors for wallpapers"_s);
        }
        return monitors;
    }

    QString shown(const QString &monitor) override
    {
        try {
            wchar_t *path = nullptr;
            winrt::check_hresult(desktop()->GetWallpaper(monitor.isEmpty() ? nullptr : win::wide(monitor), &path));
            return win::takeText(path);
        } catch (...) {
            background::caught(u"Could not read which wallpaper Windows shows"_s);
            return {};
        }
    }

    bool set(const QString &monitor, const QString &path) override
    {
        try {
            const QString file = QDir::toNativeSeparators(QDir::cleanPath(QDir().absoluteFilePath(path)));
            winrt::check_hresult(
                desktop()->SetWallpaper(monitor.isEmpty() ? nullptr : win::wide(monitor), win::wide(file)));
            return true;
        } catch (...) {
            background::caught(u"Could not set the wallpaper %1"_s.arg(path));
            return false;
        }
    }
};

DesktopWallpaper *current = nullptr;

WallpaperFit fitOf(const QSettings &desktop)
{
    if (desktop.value("TileWallpaper").toString() == u"1")
        return WallpaperFit::Tile;
    switch (desktop.value("WallpaperStyle", 10).toInt()) {
    case 0:
        return WallpaperFit::Center;
    case 2:
        return WallpaperFit::Stretch;
    case 6:
        return WallpaperFit::Fit;
    case 22:
        return WallpaperFit::Span;
    default:
        return WallpaperFit::Fill;
    }
}

} // namespace

WallpaperSettings WallpaperSettings::read()
{
    const QSettings desktop(uR"(HKEY_CURRENT_USER\Control Panel\Desktop)"_s, QSettings::NativeFormat);
    const QSettings colors(uR"(HKEY_CURRENT_USER\Control Panel\Colors)"_s, QSettings::NativeFormat);
    WallpaperSettings settings{.fit = fitOf(desktop)};
    // For example 0 120 215
    const QStringList parts = colors.value("Background").toString().split(u' ');
    if (parts.size() == 3)
        settings.background = QColor(parts[0].toInt(), parts[1].toInt(), parts[2].toInt());
    // In thousandths. Only exists if the default was changed.
    if (const int threshold = desktop.value("PanoramaThreshold").toInt(); threshold > 0)
        settings.panoramaThreshold = threshold / 1000.0;
    const Limits limits{desktop.value("MaxVirtualDesktopDimension").toInt(),
                        desktop.value("MaxMonitorDimension").toInt()};
    if (limits.desktop > 0 && limits.monitor > 0)
        settings.limits = limits;
    return settings;
}

DesktopWallpaper &DesktopWallpaper::instance()
{
    static WindowsWallpaper windows;
    return current != nullptr ? *current : windows;
}

void DesktopWallpaper::setInstance(DesktopWallpaper *wallpaper)
{
    current = wallpaper;
}
