# The folder with Qt's DLLs
set(TEST_PATH "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")

# Each file is a program of its own, so ctest runs them at the same time
set(YASB_TESTS
    addons/tst_addons_cli.cpp
    addons/tst_addons_window.cpp
    addons/tst_installer.cpp
    app/tst_addon_updates.cpp
    app/tst_app.cpp
    app/tst_watcher.cpp
    bar/tst_bar.cpp
    bar/tst_reload.cpp
    bar/tst_screens.cpp
    bar/tst_widgets.cpp
    cli/tst_cli.cpp
    cloud/tst_auto_backup.cpp
    cloud/tst_cloud_cli.cpp
    cloud/tst_cloud_window.cpp
    cloud/tst_config_files.cpp
    cloud/tst_encryption.cpp
    cloud/tst_operations.cpp
    config/tst_config.cpp
    core/tst_background.cpp
    core/tst_folder_swap.cpp
    core/tst_markdown.cpp
    core/tst_text_format.cpp
    icons/tst_icons.cpp
    qml/tst_qml_files.cpp
    services/active_window/tst_active_window.cpp
    services/apps/tst_start_apps.cpp
    services/audio/tst_audio.cpp
    services/audio_visualizer/tst_audio_visualizer.cpp
    services/battery/tst_battery.cpp
    services/bluetooth/tst_bluetooth.cpp
    services/brightness/tst_brightness.cpp
    services/clock/tst_clock.cpp
    services/common/tst_poller.cpp
    services/disk/tst_disk.cpp
    services/energy_saver/tst_energy_saver.cpp
    services/github/tst_github.cpp
    services/glazewm/tst_glazewm.cpp
    services/komorebi/tst_komorebi.cpp
    services/language/tst_language.cpp
    services/launchpad/tst_launchpad.cpp
    services/logitech/tst_logitech.cpp
    services/media/tst_media.cpp
    services/network/tst_network.cpp
    services/network_traffic/tst_network_traffic.cpp
    services/notifications/tst_notifications.cpp
    services/obs/tst_obs.cpp
    services/power_menu/tst_power_menu.cpp
    services/process/tst_process.cpp
    services/quick_launch/tst_quick_launch.cpp
    services/quick_launch/tst_quick_launch_providers.cpp
    services/quick_launch/tst_quick_launch_tools.cpp
    services/server_monitor/tst_server_monitor.cpp
    services/systray/tst_systray.cpp
    services/taskbar/tst_taskbar.cpp
    services/updates/tst_available_updates.cpp
    services/wallpapers/tst_wallpapers.cpp
    services/weather/tst_weather.cpp
    services/window_switcher/tst_window_switcher.cpp
    services/windows_desktops/tst_virtual_desktops.cpp
    updater/tst_update_cli.cpp
    updater/tst_updater.cpp
    win/events/tst_window_messages.cpp
    win/network/tst_win_network.cpp
    win/shell/tst_win_shell.cpp
    win/system/tst_win_system.cpp
    win/window/tst_win_window.cpp)
foreach(FILE ${YASB_TESTS})
    get_filename_component(TEST ${FILE} NAME_WE)
    get_filename_component(FOLDER ${CMAKE_CURRENT_SOURCE_DIR}/${FILE} DIRECTORY)
    string(REGEX REPLACE "^tst_" "" NAME ${TEST})
    add_executable(${TEST} ${FILE} support/testing.h)
    # Not beside the programs. These use Qt from where it is installed, which has the plugin that needs no screen.
    set_target_properties(${TEST} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
    target_include_directories(${TEST} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(${TEST} PRIVATE yasb_core yasb_test_dependencies)
    yasb_use_qml(${TEST} ${YASB_QML_MODULES})
    target_precompile_headers(${TEST} REUSE_FROM yasb_core)
    # Small files, as there are many tests. Only the debug build has what a debugger needs.
    target_link_options(${TEST} PRIVATE /INCREMENTAL:NO $<$<CONFIG:RelWithDebInfo>:/DEBUG:NONE>)
    # The files beside the test
    target_compile_definitions(${TEST} PRIVATE TEST_DATA="${FOLDER}"
        YASB_REPOSITORY="${PROJECT_SOURCE_DIR}")
    # Without a console, such as in ctest, Qt would write to the debugger only
    set(TEST_ENVIRONMENT "QT_FORCE_STDERR_LOGGING=1")
    if(NAME STREQUAL "widgets")
        # The longest one, as it shows every widget
        foreach(PART RANGE 3)
            add_test(NAME widgets_${PART} COMMAND ${TEST})
            set_tests_properties(widgets_${PART} PROPERTIES TIMEOUT 300 ENVIRONMENT_MODIFICATION "${TEST_PATH}"
                ENVIRONMENT "${TEST_ENVIRONMENT};YASB_TEST_PARTS=4;YASB_TEST_PART=${PART}")
        endforeach()
        continue()
    endif()
    add_test(NAME ${NAME} COMMAND ${TEST})
    set_tests_properties(${NAME} PROPERTIES TIMEOUT 300 ENVIRONMENT "${TEST_ENVIRONMENT}"
        ENVIRONMENT_MODIFICATION "${TEST_PATH}")
endforeach()

# Qt's own check of every QML file. Any warning fails it. It takes the longest, so it starts first. It checks the copies
# in the build folder, because the qmldir files are there.
add_test(NAME qmllint COMMAND Qt6::qmllint --ignore-settings --max-warnings 0
    -I ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/qml ${YASB_QML_FILES})
set_tests_properties(qmllint PROPERTIES TIMEOUT 300 COST 100)

# With the heap of the real programs, as one of its tests damages it
target_sources(tst_app PRIVATE ${PROJECT_SOURCE_DIR}/src/assets/yasb.manifest)
target_sources(tst_cli PRIVATE ${PROJECT_SOURCE_DIR}/src/cli/table.cpp)
target_sources(tst_addons_cli PRIVATE ${PROJECT_SOURCE_DIR}/src/cli/table.cpp ${PROJECT_SOURCE_DIR}/src/cli/addons.cpp
    ${PROJECT_SOURCE_DIR}/src/cli/console.cpp)
target_sources(tst_cloud_cli PRIVATE ${PROJECT_SOURCE_DIR}/src/cli/table.cpp ${PROJECT_SOURCE_DIR}/src/cli/cloud.cpp
    ${PROJECT_SOURCE_DIR}/src/cli/console.cpp)
target_sources(tst_update_cli PRIVATE ${PROJECT_SOURCE_DIR}/src/cli/table.cpp ${PROJECT_SOURCE_DIR}/src/cli/update.cpp
    ${PROJECT_SOURCE_DIR}/src/cli/console.cpp)
# It starts copies of itself, which need no console window
set_target_properties(tst_updater PROPERTIES WIN32_EXECUTABLE ON)
