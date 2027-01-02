# Contributing

This page is for working on YASB itself. If you want to make a widget, theme or layout, see
[Writing widgets](./Writing-Widgets) and [Addons](./Addons) instead.

## Requirements

You need Windows 10 or 11 and these tools:

```powershell
winget install -e --id Git.Git
winget install -e --id Microsoft.PowerShell
winget install -e --id Kitware.CMake
winget install -e --id Ninja-build.Ninja
winget install -e --id Microsoft.VisualStudio.BuildTools --override "--passive --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
```

The last one is the C++ compiler. You don't need it if you have Visual Studio with the "Desktop development with C++"
workload.

Only if you want to build the installer:

```powershell
winget install -e --id Microsoft.DotNet.SDK.10
```

### Install Qt

1. Download and run the [Qt Online Installer](https://www.qt.io/download-qt-installer-oss). You need a Qt account, which
   is free.
2. Choose a folder.
3. Select **Custom Installation**.
4. Select only these three components:

| Open | Select |
|------|--------|
| Qt > Qt 6.12.1 | **MSVC 2022 64-bit** |
| Qt > Qt 6.12.1 > Additional Libraries | **Qt Image Formats** |
| Qt > Qt 6.12.1 > Additional Libraries | **Qt WebSockets** |

Then tell CMake where Qt is. Put your own folder in this command, run it once and open a new PowerShell window:

```powershell
[Environment]::SetEnvironmentVariable("CMAKE_PREFIX_PATH", "D:\Qt\6.12.1\msvc2022_64", "User")
```

If you change to another Qt later, delete the `build` folder.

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

YASB's own QML files are part of `yasb.exe`. After changing one, exit YASB and run `.\tools\build.ps1 -Run` again.
Widgets, themes and layouts in your config folder only need to be saved.

## Visual Studio Code

1. Open the folder and install the recommended extensions.
2. Build YASB once, otherwise VS Code can't find the headers and QML types.
3. Press F5 to build and debug.

For QML autocompletion, add the path of `qmlls.exe` in your Qt folder to your user settings:

```json
"qt-qml.qmlls.customExePath": "D:/Qt/6.12.1/msvc2022_64/bin/qmlls.exe"
```

## Add a service

See `src/services/battery` for an example.

1. Create the class in a new folder in `src/services`. Add `QML_ELEMENT` below `Q_OBJECT`, so widgets can use it.
2. Add the files to the list in `src/CMakeLists.txt`.
3. Add a test in `tests/services/<service>/tst_<service>.cpp` and list it in `tests/CMakeLists.txt`.
4. Add the widget's files to `src/qml/Yasb/Widgets/CMakeLists.txt`, and the widget to `widgets.json` next to it.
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
