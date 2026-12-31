#pragma once

#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <optional>

struct BarConfig;
struct YasbConfig;

struct WidgetFile
{
    QString name;
    QString path;
};

// Finds built-in widgets and the ones in the user's config folder
namespace widgets {

// The name of the QML file in the folder of a widget or theme. For amnweb.clock this is clock.qml.
QString fileName(const QString &name);
QString userFile(const QString &name);

// The manifests of all built-in widgets by ID, from widgets.json
QVariantMap builtinManifests();

// The manifest of a built-in widget, ignoring case. Empty if there is none with this name.
QVariantMap builtinManifest(const QString &name);
// Checks the manifest of the user's widget. Returns why it doesn't work with this version of YASB, or an empty string
// if it does or has no manifest.
QString manifestProblem(const QString &name);

// Reads the manifest in the folder of an addon or widget. Throws a QString if it is invalid.
std::optional<QJsonObject> folderManifest(const QString &folder);

// Finds the file of a widget, ignoring case. The user's widget is preferred, unless its manifest says that it doesn't
// work with this version.
QString find(const QString &name);
QMap<QString, QList<WidgetFile>> ofBar(const BarConfig &bar);

// Returns a message for every widget in the bars that doesn't exist or doesn't work with this version
QStringList undefined(const YasbConfig &config);
QStringList outdated(const YasbConfig &config);

} // namespace widgets
