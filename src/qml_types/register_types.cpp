#include "qml_types/register_types.h"

#include "addons/addons.h"
#include "app/about.h"
#include "app/setup.h"
#include "bar/backdrop.h"
#include "bar/bar_context.h"
#include "cloud/cloud.h"
#include "icons/icon_provider.h"
#include "icons/icon_service.h"
#include "qml_types/environment.h"
#include "qml_types/file_store.h"
#include "qml_types/hotkey.h"
#include "qml_types/markdown.h"
#include "services/active_window/active_window_tracker.h"
#include "services/audio/audio_input.h"
#include "services/audio/audio_output.h"
#include "services/audio_visualizer/audio_levels.h"
#include "services/battery/battery.h"
#include "services/battery/battery_history.h"
#include "services/bluetooth/bluetooth_monitor.h"
#include "services/bluetooth/device_list.h"
#include "services/brightness/display_brightness.h"
#include "services/brightness/display_list.h"
#include "services/clock/alarm_clock.h"
#include "services/clock/time_zones.h"
#include "services/cpu/cpu.h"
#include "services/disk/disk.h"
#include "services/dnd/do_not_disturb.h"
#include "services/energy_saver/energy_saver.h"
#include "services/github/github_notifications.h"
#include "services/glazewm/glazewm_binding_modes.h"
#include "services/glazewm/glazewm_tiling.h"
#include "services/glazewm/glazewm_workspace_list.h"
#include "services/gpu/gpu.h"
#include "services/komorebi/komorebi_workspaces_model.h"
#include "services/language/keyboard_language.h"
#include "services/launchpad/launchpad_apps.h"
#include "services/launchpad/launchpad_layout.h"
#include "services/logitech/logitech_device_list.h"
#include "services/logitech/logitech_monitor.h"
#include "services/media/media_art.h"
#include "services/media/now_playing.h"
#include "services/memory/memory.h"
#include "services/network/network_connections.h"
#include "services/network/wifi_network_list.h"
#include "services/network/wifi_networks.h"
#include "services/network_traffic/network_traffic.h"
#include "services/notifications/notification_center.h"
#include "services/notifications/notifier.h"
#include "services/obs/obs_studio.h"
#include "services/power_menu/power_session.h"
#include "services/power_mode/power_modes.h"
#include "services/power_plan/power_plans.h"
#include "services/process/process.h"
#include "services/quick_launch/quick_launch_search.h"
#include "services/quick_launch/result_model.h"
#include "services/recycle_bin/recycle_bin.h"
#include "services/server_monitor/server_checks.h"
#include "services/systray/icon_list.h"
#include "services/systray/systray_model.h"
#include "services/systray/tray_icons.h"
#include "services/taskbar/taskbar_apps.h"
#include "services/taskbar/window_thumbnail.h"
#include "services/theme/windows_theme.h"
#include "services/updates/available_updates.h"
#include "services/user/user.h"
#include "services/wallpapers/wallpaper_library.h"
#include "services/wallpapers/wallpaper_thumbnail.h"
#include "services/weather/weather_forecast.h"
#include "services/window_switcher/window_list.h"
#include "services/windows_desktops/virtual_desktops.h"
#include "updater/updater.h"

#include <QQuickImageProvider>

namespace {

constexpr char URI[] = "Yasb";

template<typename T>
void creatable(const char *name)
{
    qmlRegisterType<T>(URI, 1, 0, name);
}

template<typename T>
void uncreatable(const char *name)
{
    qmlRegisterUncreatableType<T>(URI, 1, 0, name, u"%1 is created by YASB"_s.arg(QLatin1StringView(name)));
}

template<typename T>
void singleton(const char *name)
{
    qmlRegisterSingletonType<T>(URI, 1, 0, name, [](QQmlEngine *, QJSEngine *) -> QObject * { return new T; });
}

} // namespace

void registerQmlTypes()
{
    uncreatable<About>("About");
    creatable<ActiveWindowTracker>("ActiveWindowTracker");
    uncreatable<Addons>("Addons");
    creatable<AlarmClock>("AlarmClock");
    creatable<AudioInput>("AudioInput");
    creatable<AudioLevels>("AudioLevels");
    creatable<AudioOutput>("AudioOutput");
    creatable<AvailableUpdates>("AvailableUpdates");
    creatable<Backdrop>("Backdrop");
    uncreatable<BarContext>("BarContext");
    creatable<BatteryHistory>("BatteryHistory");
    creatable<BatteryMonitor>("BatteryMonitor");
    creatable<BluetoothMonitor>("BluetoothMonitor");
    uncreatable<Cloud>("Cloud");
    creatable<CpuMonitor>("CpuMonitor");
    uncreatable<DeviceList>("DeviceList");
    creatable<DiskMonitor>("DiskMonitor");
    creatable<DisplayBrightness>("DisplayBrightness");
    uncreatable<DisplayList>("DisplayList");
    creatable<DoNotDisturb>("DoNotDisturb");
    singleton<EnergySaver>("EnergySaver");
    singleton<Environment>("Environment");
    singleton<FileStore>("FileStore");
    creatable<GitHubNotifications>("GitHubNotifications");
    creatable<GlazewmBindingModes>("GlazewmBindingModes");
    creatable<GlazewmTiling>("GlazewmTiling");
    creatable<GlazewmWorkspaceList>("GlazewmWorkspaceList");
    creatable<GpuMonitor>("GpuMonitor");
    creatable<Hotkey>("Hotkey");
    uncreatable<IconList>("IconList");
    creatable<KeyboardLanguage>("KeyboardLanguage");
    creatable<KomorebiWorkspacesModel>("KomorebiWorkspacesModel");
    creatable<LaunchpadApps>("LaunchpadApps");
    uncreatable<LaunchpadLayout>("LaunchpadLayout");
    uncreatable<LogitechDeviceList>("LogitechDeviceList");
    creatable<LogitechMonitor>("LogitechMonitor");
    singleton<Markdown>("Markdown");
    creatable<MemoryMonitor>("MemoryMonitor");
    creatable<NetworkConnections>("NetworkConnections");
    creatable<NetworkTrafficMonitor>("NetworkTrafficMonitor");
    creatable<NotificationCenter>("NotificationCenter");
    singleton<Notifier>("Notifier");
    creatable<NowPlaying>("NowPlaying");
    creatable<ObsStudio>("ObsStudio");
    singleton<PowerModes>("PowerModes");
    singleton<PowerPlans>("PowerPlans");
    creatable<PowerSession>("PowerSession");
    creatable<Process>("Process");
    creatable<QuickLaunchSearch>("QuickLaunchSearch");
    creatable<RecycleBin>("RecycleBin");
    uncreatable<ResultModel>("ResultModel");
    creatable<ServerChecks>("ServerChecks");
    uncreatable<Setup>("Setup");
    creatable<SystrayModel>("SystrayModel");
    creatable<TaskbarApps>("TaskbarApps");
    creatable<TimeZones>("TimeZones");
    uncreatable<Updater>("Updater");
    creatable<User>("User");
    creatable<VirtualDesktops>("VirtualDesktops");
    creatable<WallpaperLibrary>("WallpaperLibrary");
    creatable<WallpaperThumbnail>("WallpaperThumbnail");
    creatable<WeatherForecast>("WeatherForecast");
    uncreatable<WifiNetworkList>("WifiNetworkList");
    creatable<WifiNetworks>("WifiNetworks");
    creatable<WindowList>("WindowList");
    creatable<WindowsTheme>("WindowsTheme");
    creatable<WindowThumbnail>("WindowThumbnail");
}

void addImageProviders(QQmlEngine *engine)
{
    engine->addImageProvider(u"icon"_s, new IconProvider);
    // Create this on the GUI thread, because the provider can be called on other threads
    IconService::instance();
    engine->addImageProvider(u"systray"_s, new TrayIconProvider);
    engine->addImageProvider(u"media-art"_s, new MediaArt);
}
