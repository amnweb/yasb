# Everything YASB needs from others, and only here.
#
#   yasb_dependencies        what YASB links
#   yasb_test_dependencies   what the tests link besides

# Qt. The environment variable QT_DIR names its folder if it isn't in C:/Qt, such as D:/Qt/<version>/msvc2022_64.
set(YASB_QT_VERSION 6.12.1)
if(DEFINED ENV{QT_DIR})
    get_filename_component(YASB_QT_DIR "$ENV{QT_DIR}" ABSOLUTE)
elseif(CMAKE_SYSTEM_PROCESSOR STREQUAL "ARM64")
    set(YASB_QT_DIR "C:/Qt/${YASB_QT_VERSION}/msvc2022_arm64")
else()
    set(YASB_QT_DIR "C:/Qt/${YASB_QT_VERSION}/msvc2022_64")
endif()
list(PREPEND CMAKE_PREFIX_PATH ${YASB_QT_DIR})
# CMake keeps the Qt it found first
if(Qt6_DIR AND NOT Qt6_DIR STREQUAL "${YASB_QT_DIR}/lib/cmake/Qt6")
    message(FATAL_ERROR "This build uses Qt from ${Qt6_DIR}, but it should be ${YASB_QT_DIR}. "
                        "Delete the folder ${CMAKE_BINARY_DIR} and build again.")
endif()
# Only a static Qt links its QML plugins. Without this, CMake looks for all of them, and warns of one that needs a
# part of Qt that isn't installed. For the same reason programs use add_executable: qt_add_executable searches the QML
# files for plugins to link.
set(QT_SKIP_AUTO_QML_PLUGIN_INCLUSION ON)
# The contract test looks types up with a private class
set(QT_NO_PRIVATE_MODULE_WARNING ON)
find_package(Qt6 6.12 REQUIRED
    COMPONENTS Core Gui Network Qml QmlPrivate Quick QuickControls2 Svg Test WebSockets)
qt_standard_project_setup(REQUIRES 6.12)

include(FetchContent)

# config.yaml
set(YAML_CPP_BUILD_TESTS OFF CACHE INTERNAL "")
set(YAML_CPP_BUILD_TOOLS OFF CACHE INTERNAL "")
set(YAML_CPP_BUILD_CONTRIB OFF CACHE INTERNAL "")
set(YAML_CPP_INSTALL OFF CACHE INTERNAL "")
set(YAML_BUILD_SHARED_LIBS OFF CACHE INTERNAL "")
FetchContent_Declare(
    yaml-cpp
    GIT_REPOSITORY https://github.com/jbeder/yaml-cpp.git
    GIT_TAG 56e3bb550c91fd7005566f19c079cb7a503223cf # yaml-cpp-0.9.0
    SYSTEM
)
FetchContent_MakeAvailable(yaml-cpp)
target_compile_options(yaml-cpp PRIVATE /wd4267)

# ZIP files, for addons and backups. miniz asks for a CMake so old that CMake warns of it.
set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
FetchContent_Declare(
    miniz
    GIT_REPOSITORY https://github.com/richgel999/miniz.git
    GIT_TAG 77d0dce8627735138c51770d1799a1ef48f2117d # 3.1.2
    SYSTEM
)
FetchContent_MakeAvailable(miniz)
# It asks for this format itself
set_target_properties(miniz PROPERTIES MSVC_DEBUG_INFORMATION_FORMAT ProgramDatabase)
unset(CMAKE_POLICY_VERSION_MINIMUM)

# Microsoft's description of the interface winget has for other programs, and C++ headers made from it
set(YASB_WINGET_VERSION 1.29.380)
FetchContent_Declare(
    winget-interop
    URL https://api.nuget.org/v3-flatcontainer/microsoft.windowspackagemanager.cominterop/${YASB_WINGET_VERSION}/microsoft.windowspackagemanager.cominterop.${YASB_WINGET_VERSION}.nupkg
    URL_HASH SHA256=09656d66cf4f5d101ea4ed3fedb0733ca76fa224dfe6ad758be247903e9de696
    DOWNLOAD_NAME winget-interop.zip
)
FetchContent_MakeAvailable(winget-interop)
set(YASB_WINGET_WINMD ${winget-interop_SOURCE_DIR}/lib/uap10.0/Microsoft.Management.Deployment.winmd)
set(YASB_WINGET_HEADERS ${CMAKE_BINARY_DIR}/generated/winget)
if(NOT EXISTS ${YASB_WINGET_HEADERS}/winrt/Microsoft.Management.Deployment.h)
    # The one of the Windows SDK that the compiler uses, as its other headers have to be of the same version
    string(REGEX REPLACE "[\\/]+$" "" YASB_SDK_VERSION "$ENV{WindowsSDKVersion}")
    find_program(YASB_CPPWINRT cppwinrt REQUIRED HINTS "$ENV{WindowsSdkVerBinPath}/x64")
    execute_process(COMMAND ${YASB_CPPWINRT} -in ${YASB_WINGET_WINMD} -ref ${YASB_SDK_VERSION} -out ${YASB_WINGET_HEADERS}
        COMMAND_ERROR_IS_FATAL ANY)
endif()

add_library(yasb_dependencies INTERFACE)
target_include_directories(yasb_dependencies SYSTEM INTERFACE ${YASB_WINGET_HEADERS})
target_link_libraries(yasb_dependencies INTERFACE
    Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Svg Qt6::WebSockets
    miniz yaml-cpp::yaml-cpp
    # Parts of Windows
    advapi32 bcrypt bluetoothapis cfgmgr32 crypt32 d3d11 dwmapi dxgi dxva2 hid iphlpapi ntdll ole32 oleaut32 pdh
    powrprof psapi secur32 setupapi shell32 shlwapi taskschd user32 uxtheme version windowsapp winmm winsqlite3 wlanapi
    ws2_32 wuguid)

add_library(yasb_test_dependencies INTERFACE)
target_link_libraries(yasb_test_dependencies INTERFACE Qt6::Test Qt6::QmlPrivate)
