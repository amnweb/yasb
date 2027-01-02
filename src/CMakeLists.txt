set(YASB_QML_DIR ${CMAKE_CURRENT_SOURCE_DIR}/qml)
set(YASB_ASSETS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/assets)
set(YASB_CMAKE_DIR ${PROJECT_SOURCE_DIR}/cmake)

if(YASB_CHANNEL MATCHES "^preview")
    set(YASB_ICON ${YASB_ASSETS_DIR}/images/app_icon_pre.ico)
elseif(YASB_CHANNEL MATCHES "^(dev|pr)-")
    set(YASB_ICON ${YASB_ASSETS_DIR}/images/app_icon_dev.ico)
else()
    set(YASB_ICON ${YASB_ASSETS_DIR}/images/app_icon.ico)
endif()

string(REPLACE ".ico" ".png" YASB_ICON_PNG ${YASB_ICON})

execute_process(COMMAND git rev-parse --short=8 HEAD
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
    OUTPUT_VARIABLE YASB_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT YASB_COMMIT)
    set(YASB_COMMIT "unknown")
endif()
if(EXISTS ${PROJECT_SOURCE_DIR}/.git/logs/HEAD)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/.git/logs/HEAD)
endif()
configure_file(core/version.cpp.in ${CMAKE_CURRENT_BINARY_DIR}/generated/core/version.cpp @ONLY)

# Everything but the main functions, so the tests can link it. Add new files here.
set(YASB_SOURCES
    addons/addon.cpp addons/addon.h
    addons/addon_settings.cpp addons/addon_settings.h
    addons/addons.cpp addons/addons.h
    addons/author_statistics.cpp addons/author_statistics.h
    addons/config_swap.cpp addons/config_swap.h
    addons/installer.cpp addons/installer.h
    addons/repository.cpp addons/repository.h
    addons/settings_copy.cpp addons/settings_copy.h
    addons/web.cpp addons/web.h
    app/about.cpp app/about.h
    app/addon_updates.cpp app/addon_updates.h
    app/alerts.cpp app/alerts.h
    app/app_window.cpp app/app_window.h
    app/application.cpp app/application.h
    app/bar_process.cpp app/bar_process.h
    app/command_client.cpp app/command_client.h
    app/command_server.cpp app/command_server.h
    app/config_watcher.cpp app/config_watcher.h
    app/lifecycle.cpp app/lifecycle.h
    app/qt_setup.cpp app/qt_setup.h
    app/setup.cpp app/setup.h
    app/setup_files.cpp app/setup_files.h
    app/single_instance.cpp app/single_instance.h
    app/tool_window.cpp app/tool_window.h
    app/tray.cpp app/tray.h
    bar/animator.cpp bar/animator.h
    bar/app_bars.cpp bar/app_bars.h
    bar/auto_hide.cpp bar/auto_hide.h
    bar/backdrop.cpp bar/backdrop.h
    bar/bar_content.cpp bar/bar_content.h
    bar/bar_context.cpp bar/bar_context.h
    bar/bar_manager.cpp bar/bar_manager.h
    bar/bar_window.cpp bar/bar_window.h
    bar/geometry.cpp bar/geometry.h
    bar/graphics_memory.cpp bar/graphics_memory.h
    bar/hotkey.h
    bar/maximized.cpp bar/maximized.h
    bar/revisions.cpp bar/revisions.h
    bar/widget_hotkeys.cpp bar/widget_hotkeys.h
    cloud/api.cpp cloud/api.h
    cloud/auto_backup.cpp cloud/auto_backup.h
    cloud/backup_list.cpp cloud/backup_list.h
    cloud/cloud.cpp cloud/cloud.h
    cloud/cloud_settings.cpp cloud/cloud_settings.h
    cloud/config_files.cpp cloud/config_files.h
    cloud/encryption.cpp cloud/encryption.h
    cloud/models.cpp cloud/models.h
    cloud/operations.cpp cloud/operations.h
    cloud/outside.cpp cloud/outside.h
    cloud/session.cpp cloud/session.h
    cloud/sign_in.cpp cloud/sign_in.h
    config/config.cpp config/config.h
    config/dotenv.cpp config/dotenv.h
    config/environment.h
    config/file_store.cpp config/file_store.h
    config/problems.cpp config/problems.h
    config/qml_ini.cpp config/qml_ini.h
    config/widget_files.cpp config/widget_files.h
    config/yaml_value.cpp config/yaml_value.h
    core/background.cpp core/background.h
    core/files.cpp core/files.h
    core/folder_swap.cpp core/folder_swap.h
    core/json_file.cpp core/json_file.h
    core/links.cpp core/links.h
    core/log.cpp core/log.h
    core/markdown.cpp core/markdown.h
    core/markdown_text.cpp core/markdown_text.h
    core/paths.cpp core/paths.h
    core/pch.h
    core/text_decoder.cpp core/text_decoder.h
    core/text_format.cpp core/text_format.h
    core/version.h
    core/zip_file.cpp core/zip_file.h
    icons/extract.cpp icons/extract.h
    icons/icon_loader.cpp icons/icon_loader.h
    icons/icon_provider.cpp icons/icon_provider.h
    icons/icon_service.cpp icons/icon_service.h
    icons/icon_source.cpp icons/icon_source.h
    icons/image_providers.cpp icons/image_providers.h
    services/active_window/active_window_tracker.cpp services/active_window/active_window_tracker.h
    services/apps/start_apps.cpp services/apps/start_apps.h
    services/apps/start_reader.cpp
    services/audio/audio_device.cpp services/audio/audio_device.h
    services/audio/audio_endpoint.cpp services/audio/audio_endpoint.h
    services/audio/audio_input.cpp services/audio/audio_input.h
    services/audio/audio_output.cpp services/audio/audio_output.h
    services/audio/device_names.cpp services/audio/device_names.h
    services/audio_visualizer/audio_capture.cpp services/audio_visualizer/audio_capture.h
    services/audio_visualizer/audio_levels.cpp services/audio_visualizer/audio_levels.h
    services/audio_visualizer/loopback_capture.cpp services/audio_visualizer/loopback_capture.h
    services/audio_visualizer/spectrum.cpp services/audio_visualizer/spectrum.h
    services/battery/battery.cpp services/battery/battery.h
    services/battery/battery_history.cpp services/battery/battery_history.h
    services/battery/battery_records.cpp services/battery/battery_records.h
    services/battery/battery_status.cpp services/battery/battery_status.h
    services/bluetooth/bluetooth_audio.cpp services/bluetooth/bluetooth_audio.h
    services/bluetooth/bluetooth_battery.cpp services/bluetooth/bluetooth_battery.h
    services/bluetooth/bluetooth_device.cpp services/bluetooth/bluetooth_device.h
    services/bluetooth/bluetooth_monitor.cpp services/bluetooth/bluetooth_monitor.h
    services/bluetooth/bluetooth_reader.cpp services/bluetooth/bluetooth_reader.h
    services/bluetooth/bluetooth_service.cpp services/bluetooth/bluetooth_service.h
    services/bluetooth/device_list.cpp services/bluetooth/device_list.h
    services/bluetooth/watched_devices.cpp services/bluetooth/watched_devices.h
    services/brightness/brightness.cpp services/brightness/brightness.h
    services/brightness/display_brightness.cpp services/brightness/display_brightness.h
    services/brightness/display_io.cpp services/brightness/display_io.h
    services/brightness/display_list.cpp services/brightness/display_list.h
    services/clock/alarm_clock.cpp services/clock/alarm_clock.h
    services/clock/alarms.cpp services/clock/alarms.h
    services/clock/cities.cpp services/clock/cities.h
    services/clock/time_zones.cpp services/clock/time_zones.h
    services/common/http.cpp services/common/http.h
    services/common/numbers.h
    services/common/poller.h
    services/common/row_list.h
    services/common/shared.h
    services/cpu/cpu.cpp services/cpu/cpu.h
    services/disk/disk.cpp services/disk/disk.h
    services/disk/disk_sensors.cpp services/disk/disk_sensors.h
    services/dnd/do_not_disturb.cpp services/dnd/do_not_disturb.h
    services/energy_saver/energy_saver.cpp services/energy_saver/energy_saver.h
    services/github/github_account.cpp services/github/github_account.h
    services/github/github_api.cpp services/github/github_api.h
    services/github/github_feed.cpp services/github/github_feed.h
    services/github/github_notification.cpp services/github/github_notification.h
    services/github/github_notifications.cpp services/github/github_notifications.h
    services/github/github_sign_in.cpp services/github/github_sign_in.h
    services/glazewm/glazewm_binding_modes.cpp services/glazewm/glazewm_binding_modes.h
    services/glazewm/glazewm_client.cpp services/glazewm/glazewm_client.h
    services/glazewm/glazewm_connection.cpp services/glazewm/glazewm_connection.h
    services/glazewm/glazewm_tiling.cpp services/glazewm/glazewm_tiling.h
    services/glazewm/glazewm_workspace_list.cpp services/glazewm/glazewm_workspace_list.h
    services/gpu/gpu.cpp services/gpu/gpu.h
    services/gpu/gpu_sensors.cpp services/gpu/gpu_sensors.h
    services/komorebi/komorebi_feed.cpp services/komorebi/komorebi_feed.h
    services/komorebi/komorebi_listener.cpp services/komorebi/komorebi_listener.h
    services/komorebi/komorebi_workspaces_model.cpp services/komorebi/komorebi_workspaces_model.h
    services/language/keyboard_language.cpp services/language/keyboard_language.h
    services/launchpad/launchpad_apps.cpp services/launchpad/launchpad_apps.h
    services/launchpad/launchpad_layout.cpp services/launchpad/launchpad_layout.h
    services/logitech/hid_collection.cpp services/logitech/hid_collection.h
    services/logitech/hidpp.cpp services/logitech/hidpp.h
    services/logitech/logitech_device_list.cpp services/logitech/logitech_device_list.h
    services/logitech/logitech_devices.cpp services/logitech/logitech_devices.h
    services/logitech/logitech_monitor.cpp services/logitech/logitech_monitor.h
    services/logitech/logitech_service.cpp services/logitech/logitech_service.h
    services/media/media_app.cpp services/media/media_app.h
    services/media/media_art.cpp services/media/media_art.h
    services/media/media_player.cpp services/media/media_player.h
    services/media/media_service.cpp services/media/media_service.h
    services/media/media_sessions.cpp services/media/media_sessions.h
    services/media/now_playing.cpp services/media/now_playing.h
    services/memory/memory_monitor.cpp services/memory/memory_monitor.h
    services/network/connection_watcher.cpp services/network/connection_watcher.h
    services/network/network_connection.cpp services/network/network_connection.h
    services/network/network_connections.cpp services/network/network_connections.h
    services/network/wifi_network_list.cpp services/network/wifi_network_list.h
    services/network/wifi_networks.cpp services/network/wifi_networks.h
    services/network/wifi_service.cpp services/network/wifi_service.h
    services/network_traffic/network_traffic.cpp services/network_traffic/network_traffic.h
    services/network_traffic/network_usage.cpp services/network_traffic/network_usage.h
    services/notifications/notification.cpp services/notifications/notification.h
    services/notifications/notification_center.cpp services/notifications/notification_center.h
    services/notifications/notification_service.cpp services/notifications/notification_service.h
    services/notifications/notifier.cpp services/notifications/notifier.h
    services/notifications/toast_activation.cpp services/notifications/toast_activation.h
    services/notifications/toast_content.cpp services/notifications/toast_content.h
    services/notifications/toast_images.cpp services/notifications/toast_images.h
    services/obs/obs_connection.cpp services/obs/obs_connection.h
    services/obs/obs_studio.cpp services/obs/obs_studio.h
    services/power_menu/power_session.cpp services/power_menu/power_session.h
    services/power_mode/power_modes.cpp services/power_mode/power_modes.h
    services/power_plan/power_plans.cpp services/power_plan/power_plans.h
    services/process/program_run.cpp services/process/program_run.h
    services/process/process_runner.cpp services/process/process_runner.h
    services/quick_launch/calculation.cpp services/quick_launch/calculation.h
    services/quick_launch/colors.cpp services/quick_launch/colors.h
    services/quick_launch/file_icons.cpp services/quick_launch/file_icons.h
    services/quick_launch/fuzzy.cpp services/quick_launch/fuzzy.h
    services/quick_launch/provider.cpp services/quick_launch/provider.h
    services/quick_launch/provider_list.cpp services/quick_launch/provider_list.h
    services/quick_launch/quick_launch_search.cpp services/quick_launch/quick_launch_search.h
    services/quick_launch/result_model.cpp services/quick_launch/result_model.h
    services/quick_launch/result_text.cpp services/quick_launch/result_text.h
    services/quick_launch/search_result.cpp services/quick_launch/search_result.h
    services/quick_launch/search_thread.cpp services/quick_launch/search_thread.h
    services/quick_launch/ssh_config.cpp services/quick_launch/ssh_config.h
    services/quick_launch/terminal.cpp services/quick_launch/terminal.h
    services/quick_launch/wsl_distributions.cpp services/quick_launch/wsl_distributions.h
    services/quick_launch/files/disk_search.cpp services/quick_launch/files/disk_search.h
    services/quick_launch/files/everything.cpp services/quick_launch/files/everything.h
    services/quick_launch/files/found_file.cpp services/quick_launch/files/found_file.h
    services/quick_launch/files/index_search.cpp services/quick_launch/files/index_search.h
    services/quick_launch/providers/apps.cpp
    services/quick_launch/providers/binance.cpp
    services/quick_launch/providers/bookmarks.cpp
    services/quick_launch/providers/calculator.cpp
    services/quick_launch/providers/clipboard_history.cpp
    services/quick_launch/providers/color.cpp
    services/quick_launch/providers/currency.cpp
    services/quick_launch/providers/dev_tools.cpp
    services/quick_launch/providers/emoji.cpp
    services/quick_launch/providers/file_search.cpp
    services/quick_launch/providers/github_notifications.cpp
    services/quick_launch/providers/hacker_news.cpp
    services/quick_launch/providers/ip_info.cpp
    services/quick_launch/providers/kill_process.cpp
    services/quick_launch/providers/port_viewer.cpp
    services/quick_launch/providers/providers.h
    services/quick_launch/providers/settings.cpp
    services/quick_launch/providers/snippets.cpp
    services/quick_launch/providers/ssh.cpp
    services/quick_launch/providers/system_commands.cpp
    services/quick_launch/providers/unit_converter.cpp
    services/quick_launch/providers/vscode.cpp
    services/quick_launch/providers/web_search.cpp
    services/quick_launch/providers/window_switcher.cpp
    services/quick_launch/providers/windows_terminal.cpp
    services/quick_launch/providers/world_clock.cpp
    services/quick_launch/providers/wsl.cpp
    services/recycle_bin/recycle_bin.cpp services/recycle_bin/recycle_bin.h
    services/recycle_bin/recycle_bin_monitor.cpp services/recycle_bin/recycle_bin_monitor.h
    services/server_monitor/saved_servers.cpp services/server_monitor/saved_servers.h
    services/server_monitor/server.cpp services/server_monitor/server.h
    services/server_monitor/server_check.cpp services/server_monitor/server_check.h
    services/server_monitor/server_checks.cpp services/server_monitor/server_checks.h
    services/server_monitor/server_feed.cpp services/server_monitor/server_feed.h
    services/systray/icon_list.cpp services/systray/icon_list.h
    services/systray/systray_model.cpp services/systray/systray_model.h
    services/systray/tray_hook.cpp services/systray/tray_hook.h
    services/systray/tray_icons.cpp services/systray/tray_icons.h
    services/systray/tray_menu.cpp services/systray/tray_menu.h
    services/systray/tray_message.cpp services/systray/tray_message.h
    services/systray/tray_monitor.cpp services/systray/tray_monitor.h
    services/systray/tray_source.h
    services/taskbar/jump_list.cpp services/taskbar/jump_list.h
    services/taskbar/taskbar_apps.cpp services/taskbar/taskbar_apps.h
    services/taskbar/taskbar_pins.cpp services/taskbar/taskbar_pins.h
    services/taskbar/window_thumbnail.cpp services/taskbar/window_thumbnail.h
    services/theme/windows_theme.cpp services/theme/windows_theme.h
    services/updates/available_updates.cpp services/updates/available_updates.h
    services/updates/scoop.cpp services/updates/scoop.h
    services/updates/skipped_versions.cpp services/updates/skipped_versions.h
    services/updates/update_source.cpp services/updates/update_source.h
    services/updates/update_terminal.cpp services/updates/update_terminal.h
    services/updates/update_tools.cpp services/updates/update_tools.h
    services/updates/windows_update.cpp services/updates/windows_update.h
    services/updates/winget.cpp services/updates/winget.h
    services/user/user.cpp services/user/user.h
    services/wallpapers/desktop_wallpaper.cpp services/wallpapers/desktop_wallpaper.h
    services/wallpapers/thumbnail_cache.cpp services/wallpapers/thumbnail_cache.h
    services/wallpapers/transition_effects.cpp services/wallpapers/transition_effects.h
    services/wallpapers/wallpaper_changer.cpp services/wallpapers/wallpaper_changer.h
    services/wallpapers/wallpaper_files.cpp services/wallpapers/wallpaper_files.h
    services/wallpapers/wallpaper_layout.cpp services/wallpapers/wallpaper_layout.h
    services/wallpapers/wallpaper_library.cpp services/wallpapers/wallpaper_library.h
    services/wallpapers/wallpaper_thumbnail.cpp services/wallpapers/wallpaper_thumbnail.h
    services/wallpapers/wallpaper_transition.cpp services/wallpapers/wallpaper_transition.h
    services/weather/open_meteo.cpp services/weather/open_meteo.h
    services/weather/weather_codes.cpp services/weather/weather_codes.h
    services/weather/weather_data.h
    services/weather/weather_feed.cpp services/weather/weather_feed.h
    services/weather/weather_forecast.cpp services/weather/weather_forecast.h
    services/weather/weather_model.cpp services/weather/weather_model.h
    services/weather/weather_places.cpp services/weather/weather_places.h
    services/window_switcher/window_list.cpp services/window_switcher/window_list.h
    services/windows/app_id.cpp services/windows/app_id.h
    services/windows/installed_app.cpp services/windows/installed_app.h
    services/windows/open_window.cpp services/windows/open_window.h
    services/windows/start_menu.cpp services/windows/start_menu.h
    services/windows/window_icons.cpp services/windows/window_icons.h
    services/windows/window_tracker.cpp services/windows/window_tracker.h
    services/windows_desktops/desktops_service.cpp services/windows_desktops/desktops_service.h
    services/windows_desktops/desktops_worker.cpp services/windows_desktops/desktops_worker.h
    services/windows_desktops/virtual_desktops.cpp services/windows_desktops/virtual_desktops.h
    updater/outside.cpp updater/outside.h
    updater/release.cpp updater/release.h
    updater/update.cpp updater/update.h
    updater/update_check.cpp updater/update_check.h
    updater/updater.cpp updater/updater.h
    win/handle.h
    win/text.cpp win/text.h
    win/windows.cpp win/windows.h
    win/events/folder_watch.cpp win/events/folder_watch.h
    win/events/hotkeys.cpp win/events/hotkeys.h
    win/events/native_window.cpp win/events/native_window.h
    win/events/shell_hook.cpp win/events/shell_hook.h
    win/events/window_events.cpp win/events/window_events.h
    win/events/window_messages.cpp win/events/window_messages.h
    win/events/wnf.cpp win/events/wnf.h
    win/network/network_adapters.cpp win/network/network_adapters.h
    win/network/ports.cpp win/network/ports.h
    win/network/radio.cpp win/network/radio.h
    win/network/wlan.cpp win/network/wlan.h
    win/shell/shell.cpp win/shell/shell.h
    win/shell/shortcut.cpp win/shell/shortcut.h
    win/shell/toast.cpp win/shell/toast.h
    win/shell/virtual_desktop_interfaces.h
    win/shell/virtual_desktops.cpp win/shell/virtual_desktops.h
    win/system/data_protection.cpp win/system/data_protection.h
    win/system/fonts.cpp win/system/fonts.h
    win/system/pdh.cpp win/system/pdh.h
    win/system/pipe_server.cpp win/system/pipe_server.h
    win/system/power_scheme.cpp win/system/power_scheme.h
    win/system/process.cpp win/system/process.h
    win/system/run_program.cpp win/system/run_program.h
    win/system/scheduled_task.cpp win/system/scheduled_task.h
    win/system/sqlite.cpp win/system/sqlite.h
    win/system/type_text.cpp win/system/type_text.h
    win/window/app_bar.cpp win/window/app_bar.h
    win/window/composition.cpp win/window/composition.h
    win/window/compositor.cpp win/window/compositor.h
    win/window/desktop.cpp win/window/desktop.h
    win/window/dwm.cpp win/window/dwm.h
    win/window/peek.cpp win/window/peek.h
    win/window/region.cpp win/window/region.h
    win/window/title_bar.cpp win/window/title_bar.h
    win/window/window_actions.cpp win/window/window_actions.h
    win/window/window_place.cpp win/window/window_place.h)
qt_add_library(yasb_core STATIC ${YASB_SOURCES} ${CMAKE_CURRENT_BINARY_DIR}/generated/core/version.cpp)

# The QML modules. They are inside the programs, and in this folder for editors and for copies of widgets. Yasb has
# every class with QML_ELEMENT, the others are the folders in qml/Yasb.
set(QT_QML_OUTPUT_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/qml)
qt_add_qml_module(yasb_core URI Yasb VERSION 1.0 DEPENDENCIES QtQuick)
# Qt's generated code includes the headers of these classes by file name only. The folder win has no such class, and
# its windows.h would hide the one of Windows.
foreach(FILE ${YASB_SOURCES})
    get_filename_component(FOLDER ${FILE} DIRECTORY)
    if(NOT FOLDER MATCHES "^win")
        target_include_directories(yasb_core PRIVATE ${FOLDER})
    endif()
endforeach()

target_include_directories(yasb_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}/generated)
# It takes 450 MB, so the programs and tests use this one too instead of making their own
target_precompile_headers(yasb_core PRIVATE core/pch.h)
set_target_properties(yasb_core PROPERTIES CXX_COMPILER_LAUNCHER "")
target_compile_definitions(yasb_core
    PUBLIC
        UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
        QT_NO_CAST_TO_ASCII QT_NO_CAST_FROM_BYTEARRAY QT_NO_FOREACH QT_MESSAGELOGCONTEXT
        QT_DISABLE_DEPRECATED_UP_TO=0x060C00)
# Not for the whole library, as whoever shares its precompiled header needs the same definitions
set_source_files_properties(core/paths.cpp PROPERTIES COMPILE_DEFINITIONS
    "YASB_SOURCE_ASSETS=\"${YASB_ASSETS_DIR}\";YASB_BUILT_QML=\"${QT_QML_OUTPUT_DIRECTORY}\"")
# C4702 is about unreachable code, which the optimizer finds in Qt's own templates
target_compile_options(yasb_core PUBLIC /W4 /wd4702 /permissive- /utf-8 /EHsc /MP)
target_link_libraries(yasb_core PUBLIC yasb_dependencies)

qt_add_resources(yasb_core quick_launch PREFIX /quick_launch
    BASE services/quick_launch/providers FILES services/quick_launch/providers/emoji.json)
qt_add_resources(yasb_core widgets PREFIX /widgets
    BASE qml/Yasb/Widgets FILES qml/Yasb/Widgets/widgets.json)

# A module comes after the ones it imports
set(YASB_QML_MODULES AppWindow Themes Common Addons Bar Cloud Setup Widgets)
foreach(MODULE ${YASB_QML_MODULES})
    add_subdirectory(qml/Yasb/${MODULE})
    string(TOLOWER yasb_qml_${MODULE} MODULE_TARGET)
    # Visual Studio 18.13 warns about the C++ that Qt generates from the QML files
    target_compile_options(${MODULE_TARGET} PRIVATE /wd4864)
    # The resources have QML files too, the layouts and themes of the setup
    qt_query_qml_module(${MODULE_TARGET} QML_FILES MODULE_FILES RESOURCES MODULE_RESOURCES)
    list(APPEND YASB_QML_FILES ${MODULE_FILES} ${MODULE_RESOURCES})
endforeach()
list(FILTER YASB_QML_FILES INCLUDE REGEX "\\.qml$")

# Puts these QML modules into a program. Linking the plugins is what makes Qt find the modules.
function(yasb_use_qml PROGRAM)
    target_link_libraries(${PROGRAM} PRIVATE yasb_coreplugin)
    foreach(MODULE ${ARGN})
        string(TOLOWER yasb_qml_${MODULE}plugin PLUGIN)
        target_link_libraries(${PROGRAM} PRIVATE ${PLUGIN})
    endforeach()
endfunction()

# The programs find their DLLs in the folder lib beside them, a "private assembly" for Windows. So the folder of the
# programs, which the installer adds to PATH, has no DLLs that other programs could load.
if(CMAKE_SYSTEM_PROCESSOR STREQUAL "ARM64")
    set(YASB_ASSEMBLY_ARCHITECTURE arm64)
else()
    set(YASB_ASSEMBLY_ARCHITECTURE amd64)
endif()
configure_file(${YASB_CMAKE_DIR}/libraries.manifest.in ${CMAKE_CURRENT_BINARY_DIR}/generated/libraries.manifest @ONLY)
set(YASB_LIB_DIR ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/lib)

function(yasb_add_program PROGRAM PROGRAM_DESCRIPTION)
    configure_file(${YASB_CMAKE_DIR}/program.rc.in ${CMAKE_CURRENT_BINARY_DIR}/generated/${PROGRAM}.rc @ONLY)
    add_executable(${PROGRAM} ${ARGN} ${CMAKE_CURRENT_BINARY_DIR}/generated/${PROGRAM}.rc
        ${YASB_ASSETS_DIR}/yasb.manifest ${CMAKE_CURRENT_BINARY_DIR}/generated/libraries.manifest)
    # Where Qt finds its plugins and QML modules
    qt_add_resources(${PROGRAM} qt_conf PREFIX /qt/etc BASE ${YASB_CMAKE_DIR} FILES ${YASB_CMAKE_DIR}/qt.conf)
    target_link_libraries(${PROGRAM} PRIVATE yasb_core)
    target_precompile_headers(${PROGRAM} REUSE_FROM yasb_core)
    # RelWithDebInfo keeps unused code without these
    target_link_options(${PROGRAM} PRIVATE $<$<CONFIG:RelWithDebInfo>:/INCREMENTAL:NO /OPT:REF /OPT:ICF>)
endfunction()

yasb_add_program(yasb "YASB Reborn" app/main.cpp)
yasb_use_qml(yasb AppWindow Bar Common Setup Themes Widgets)
set_target_properties(yasb PROPERTIES WIN32_EXECUTABLE ON)

yasb_add_program(yasb_addons "YASB Addons" addons/main.cpp)
yasb_use_qml(yasb_addons Addons AppWindow Common Themes)
set_target_properties(yasb_addons PROPERTIES WIN32_EXECUTABLE ON)

yasb_add_program(yasb_cloud "YASB Cloud" cloud/main.cpp)
yasb_use_qml(yasb_cloud AppWindow Cloud)
set_target_properties(yasb_cloud PROPERTIES WIN32_EXECUTABLE ON)

# The tray widget loads it into Explorer. It has a build of its own, see .github/workflows/build-trayhook.yml.
set(YASB_TRAY_HOOK YASBTrayHook$<$<STREQUAL:${CMAKE_SYSTEM_PROCESSOR},ARM64>:_arm64>.dll)
add_custom_command(TARGET yasb POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/services/systray/hook/${YASB_TRAY_HOOK} ${YASB_LIB_DIR}/${YASB_TRAY_HOOK})

# With it quick launch asks Everything for files
set(YASB_EVERYTHING Everything$<IF:$<STREQUAL:${CMAKE_SYSTEM_PROCESSOR},ARM64>,ARM64,64>.dll)
add_custom_command(TARGET yasb POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/services/quick_launch/files/${YASB_EVERYTHING}
        ${YASB_LIB_DIR}/${YASB_EVERYTHING})

# Windows needs it beside the program to carry calls to winget, which is another program
add_custom_command(TARGET yasb POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${YASB_WINGET_WINMD} $<TARGET_FILE_DIR:yasb>)

yasb_add_program(yasbc "YASB Reborn command line"
    cli/main.cpp
    cli/addons.cpp cli/addons.h
    cli/cloud.cpp cli/cloud.h
    cli/console.cpp cli/console.h
    cli/crash_dumps.cpp cli/crash_dumps.h
    cli/desktops_check.cpp cli/desktops_check.h
    cli/logon_task.cpp cli/logon_task.h
    cli/table.cpp cli/table.h
    cli/update.cpp cli/update.h)

# Qt and the C++ runtime in lib, so that the programs start on a PC that has neither. The file it writes is in the folder
# it fills, so that all is copied again when that is deleted.
set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP ON)
set(CMAKE_INSTALL_UCRT_LIBRARIES OFF)
include(InstallRequiredSystemLibraries)
set(YASB_QT_COPIED ${YASB_LIB_DIR}/copied-by-build.txt)
add_custom_command(OUTPUT ${YASB_QT_COPIED}
    COMMAND Qt6::windeployqt --verbose 0 --dir ${CMAKE_RUNTIME_OUTPUT_DIRECTORY} --libdir ${YASB_LIB_DIR}
        --plugindir ${YASB_LIB_DIR}/plugins --qml-deploy-dir ${YASB_LIB_DIR}/qml
        --qmldir ${YASB_QML_DIR} --qmldir ${YASB_CMAKE_DIR}/addon_imports
        --no-translations --no-compiler-runtime --no-opengl-sw --no-system-d3d-compiler --no-system-dxc-compiler
        $<TARGET_FILE:yasb> $<TARGET_FILE:yasb_addons> $<TARGET_FILE:yasb_cloud> $<TARGET_FILE:yasbc>
    COMMAND ${CMAKE_COMMAND} -D LIB_DIR=${YASB_LIB_DIR} -D ARCHITECTURE=${YASB_ASSEMBLY_ARCHITECTURE}
        -D "RUNTIME=$<$<NOT:$<CONFIG:Debug>>:${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS}>"
        -P ${YASB_CMAKE_DIR}/finish_lib.cmake
    COMMAND ${CMAKE_COMMAND} -E touch ${YASB_QT_COPIED}
    DEPENDS ${YASB_QML_FILES} ${YASB_CMAKE_DIR}/addon_imports/AddonImports.qml
        ${YASB_CMAKE_DIR}/finish_lib.cmake CMakeLists.txt
    COMMENT "Copying Qt's files to lib"
    VERBATIM)
add_custom_target(yasb_qt ALL DEPENDS ${YASB_QT_COPIED})
add_dependencies(yasb_qt yasb yasb_addons yasb_cloud yasbc)

# What the installer packs, see the folder installer. Nothing else of the build folder gets to users.
install(TARGETS yasb yasb_addons yasb_cloud yasbc RUNTIME DESTINATION .)
install(FILES ${YASB_WINGET_WINMD} DESTINATION .)
install(DIRECTORY ${YASB_LIB_DIR} DESTINATION . PATTERN copied-by-build.txt EXCLUDE)
install(DIRECTORY ${QT_QML_OUTPUT_DIRECTORY}/Yasb DESTINATION qml
    FILES_MATCHING PATTERN qmldir PATTERN *.qmltypes PATTERN *.qml PATTERN *.svg)
install(FILES ${YASB_ICON_PNG} DESTINATION assets/images RENAME app_icon.png)
install(FILES ${YASB_ASSETS_DIR}/images/app_icon_transparent.png DESTINATION assets/images)
install(DIRECTORY ${YASB_ASSETS_DIR}/sound DESTINATION assets)

# For the tests
set(YASB_QML_MODULES ${YASB_QML_MODULES} PARENT_SCOPE)
list(TRANSFORM YASB_QML_FILES REPLACE "^${YASB_QML_DIR}" "${QT_QML_OUTPUT_DIRECTORY}")
set(YASB_QML_FILES ${YASB_QML_FILES} PARENT_SCOPE)
