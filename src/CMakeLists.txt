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

configure_file(core/version.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/core/version.h @ONLY)

file(GLOB_RECURSE YASB_SOURCES CONFIGURE_DEPENDS
    addons/*.cpp addons/*.h
    app/*.cpp app/*.h
    bar/*.cpp bar/*.h
    cloud/*.cpp cloud/*.h
    config/*.cpp config/*.h
    core/*.cpp core/*.h
    icons/*.cpp icons/*.h
    qml_types/*.cpp qml_types/*.h
    services/*.cpp services/*.h
    updater/*.cpp updater/*.h
    win/*.cpp win/*.h)
list(FILTER YASB_SOURCES EXCLUDE REGEX "/(app|addons|cloud)/main\\.cpp$|/systray/hook/")

# Everything but the main functions, so the tests can link it
qt_add_library(yasb_core STATIC ${YASB_SOURCES})
target_include_directories(yasb_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}/generated)
# It takes 450 MB, so the programs and tests use this one too instead of making their own
target_precompile_headers(yasb_core PRIVATE core/pch.h)
target_compile_definitions(yasb_core
    PUBLIC
        UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
        QT_NO_CAST_TO_ASCII QT_NO_CAST_FROM_BYTEARRAY QT_NO_FOREACH QT_MESSAGELOGCONTEXT
        QT_DISABLE_DEPRECATED_UP_TO=0x060C00)
# Not for the whole library, as whoever shares its precompiled header needs the same definitions
set_source_files_properties(core/paths.cpp PROPERTIES COMPILE_DEFINITIONS
    "YASB_SOURCE_QML=\"${YASB_QML_DIR}\";YASB_SOURCE_ASSETS=\"${YASB_ASSETS_DIR}\"")
# C4702 is about unreachable code, which the optimizer finds in Qt's own templates
target_compile_options(yasb_core PUBLIC /W4 /wd4702 /permissive- /utf-8 /EHsc /MP)
target_link_libraries(yasb_core PUBLIC yasb_dependencies)

qt_add_resources(yasb_core quick_launch PREFIX /quick_launch
    BASE services/quick_launch/providers FILES services/quick_launch/providers/emoji.json)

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
set_target_properties(yasb PROPERTIES WIN32_EXECUTABLE ON)

yasb_add_program(yasb_addons "YASB Addons" addons/main.cpp)
set_target_properties(yasb_addons PROPERTIES WIN32_EXECUTABLE ON)

yasb_add_program(yasb_cloud "YASB Cloud" cloud/main.cpp)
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

file(GLOB YASBC_SOURCES CONFIGURE_DEPENDS cli/*.cpp cli/*.h)
yasb_add_program(yasbc "YASB Reborn command line" ${YASBC_SOURCES})

# The QML types for qmlls and qmllint, which yasbc write-qml-ini names
add_custom_target(yasb_qmltypes ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/qml_types/contract ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/qmltypes)

# Qt and the C++ runtime in lib, so that the programs start on a PC that has neither. The file it writes is in the folder
# it fills, so that all is copied again when that is deleted.
file(GLOB_RECURSE YASB_QML_FILES CONFIGURE_DEPENDS ${YASB_QML_DIR}/*.qml)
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
install(DIRECTORY ${YASB_QML_DIR}/Yasb DESTINATION qml)
install(DIRECTORY qml_types/contract/ DESTINATION qmltypes)
install(FILES ${YASB_ICON_PNG} DESTINATION assets/images RENAME app_icon.png)
install(FILES ${YASB_ASSETS_DIR}/images/app_icon_transparent.png DESTINATION assets/images)
install(DIRECTORY ${YASB_ASSETS_DIR}/sound DESTINATION assets)
