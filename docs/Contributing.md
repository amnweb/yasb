# Contributing

This page is for working on YASB itself. If you want to make a widget, theme or layout, see
[Writing widgets](./Writing-Widgets) and [Addons](./Addons) instead.

## Requirements

- Windows 10 or 11
- [Git](https://git-scm.com/downloads/win)
- [PowerShell 7](https://aka.ms/powershell)
- [CMake](https://cmake.org/download/) 3.25 or newer
- [Build Tools for Visual Studio](https://visualstudio.microsoft.com/downloads/) with the "Desktop development with C++"
  workload
- Qt 6.12.1, see below
- [.NET SDK](https://dotnet.microsoft.com/download) 10 or newer, only if you want to build the installer

### Install Qt

1. Download and run the [Qt Online Installer](https://www.qt.io/download-qt-installer-oss). You need a Qt account, which
   is free.
2. Install to `C:\Qt`, the default folder.
3. Select **Custom Installation**.
4. Select only these four components:

| Open | Select |
|------|--------|
| Qt > Qt 6.12.1 | **MSVC 2022 64-bit** |
| Qt > Qt 6.12.1 > Additional Libraries | **Qt Image Formats** |
| Qt > Qt 6.12.1 > Additional Libraries | **Qt WebSockets** |
| Build Tools | **Ninja** |

Use exactly Qt 6.12.1. The build doesn't look for other versions.

If Qt is not in `C:\Qt`, set the `QT_DIR` environment variable, for example to `D:\Qt\6.12.1\msvc2022_64`.

## Build

```powershell
git clone https://github.com/amnweb/yasb.git
cd yasb
.\tools\build.ps1
```

| Command | Description |
|---------|-------------|
| `.\tools\build.ps1` | Build YASB to `build\release\bin` |
| `.\tools\build.ps1 -Run` | Build and start YASB |
| `.\tools\build.ps1 -Test` | Build and run the tests |
| `.\tools\build.ps1 -Installer` | Build the installer to `build\release\installer` |
| `.\tools\build.ps1 -Preset debug` | Debug build, can be combined with the others |

## Run

Close the installed YASB before you start your build, because only one can run at a time.

Your build uses the same config folder as the installed YASB, `%USERPROFILE%\.config\yasb`. To use a different one, set
`YASB_CONFIG_HOME`:

```powershell
$env:YASB_CONFIG_HOME = "$env:TEMP\yasb-dev"
.\tools\build.ps1 -Run
```

QML files are loaded from `src\qml`. After changing one, reload YASB. You don't have to build again.

## Visual Studio Code

1. Open the folder and install the recommended extensions.
2. Build YASB once, otherwise VS Code can't find the headers.
3. Press F5 to build and debug.

For QML autocompletion, add the path of `qmlls.exe` to your user settings:

```json
"qt-qml.qmlls.customExePath": "C:/Qt/6.12.1/msvc2022_64/bin/qmlls.exe"
```

## Project structure

| Path | Description |
|------|-------------|
| `src/qml/Yasb/Widgets` | Widgets (QML) |
| `src/qml/Yasb/Addons`, `src/addons` | Addons window |
| `src/qml/Yasb/Cloud`, `src/cloud` | Cloud window |
| `src/services` | Services, the data for the widgets |
| `src/services/quick_launch/providers` | Quick Launch providers |
| `src/bar` | Bar window: size, position, auto-hide, blur |
| `src/app` | Tray icon, startup and setup |
| `src/config` | Reads `config.yaml` |
| `src/cli` | `yasbc` commands |
| `tests` | Tests, same folders as in `src` |
| `tools` | Build scripts |
| `tools/wix` | Installer |
| `cmake/Dependencies.cmake` | Versions of Qt and the libraries |
| `CMakeLists.txt` | YASB version |
| `docs` | Documentation |

## Add a service

See `src/services/battery` for an example.

1. Create the class in a new folder in `src/services`.
2. Add everything QML can use to `src/qml_types/contract/Yasb/plugins.qmltypes`.
3. Register the class in `src/qml_types/register_types.cpp`.
4. Add a test in `tests/services/<service>/tst_<service>.cpp`.
5. Add the widget to `tests/bar/tst_widgets.cpp`.

Don't do slow work on the GUI thread, it freezes the bar. Use the helpers in `src/core/background.h`.

## Tests

Run all tests:

```powershell
.\tools\build.ps1 -Test
```

Run a single test:

```powershell
ctest --preset release -R battery
```

The tests don't use your YASB config. `qmllint` is one of them and fails on any warning in a QML file.

## Pull requests

- Run the tests before you open a pull request.
- If you fix a bug, add a test for it if possible.
- Lines can have up to 120 characters. Indent with four spaces.
- Fix all compiler warnings.
- Format C++ files with `clang-format`. VS Code does this when you save.

GitHub builds and tests every pull request on x64 and ARM64. If something fails, a bot adds a comment with the errors.

## Issues

[Open an issue](https://github.com/amnweb/yasb/issues/new/choose) to report a bug or request a feature. For bugs, add
the part of `yasb.log` where the problem happens, see [Troubleshooting](./Troubleshooting).
