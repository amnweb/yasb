#pragma once

#include <QString>
#include <QUrl>

namespace paths {

// The folder that contains yasb.exe
QString programDir();
// YASB's QML files, which are inside the program
QString qmlDir();
// The address of a file on disk or inside the program
QUrl url(const QString &path);
// The folder with the same QML modules on disk, for editors and for copies of widgets
QString qmlModulesDir();
// Whether this program is installed, or was started from the build folder
bool isInstalled();
// The folder with the DLLs of YASB and Qt
QString librariesDir();
// Next to the program if it is installed, or in the source tree during development
QString assetsDir();
QString appIcon();
QString appIconTransparent();

// YASB_CONFIG_HOME, or .config\yasb in the user's home folder
QString configDir();
QString configFile();
QString logFile();
QString widgetsDir();
QString layoutsDir();
QString themesDir();

// %LOCALAPPDATA%\YASB or a file in it. Creates the parent folder if it doesn't exist.
QString appData(const QString &file = {});

// Normalizes a path, so that it can be compared or used as a key
QString key(const QString &path);
// Returns the path with the upper and lower case it has on disk, because QML requires an exact match. If the file
// doesn't exist, the path is returned unchanged.
QString onDisk(const QString &path);
// Whether path is the folder itself or something inside it
bool isInside(const QString &path, const QString &folder);

} // namespace paths
