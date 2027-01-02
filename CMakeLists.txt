cmake_minimum_required(VERSION 3.25)
project(YASB VERSION 3.0.0 LANGUAGES CXX RC)

set(YASB_CHANNEL "stable" CACHE STRING "Release channel: stable, preview-<commit>, dev-<commit> or pr-<number>")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# In the object files, so that programs can share one precompiled header
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

if(NOT MSVC)
    message(FATAL_ERROR "YASB needs the MSVC compiler: Qt's msvc2022 kit and C++/WinRT are built for it. "
                        "Use tools/build.ps1, which sets it up, or a shell with vcvars64.bat loaded.")
endif()

include(cmake/Dependencies.cmake)

add_subdirectory(src)

include(CTest)
add_subdirectory(tests)
