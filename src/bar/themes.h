#pragma once

#include <QSet>
#include <QString>
#include <QStringList>

class QObject;
class QQmlEngine;
class Revisions;

namespace themes {

// Finds a layout or theme file from config.yaml, ignoring case. name can be a .qml path relative to the config folder,
// an addon such as amnweb.nord, which is nord.qml in folder/amnweb.nord, or the name of a .qml file in folder. If the
// file doesn't exist, the expected path is returned.
QString configFile(const QString &name, const QString &folder);
// The file of a theme from config.yaml. Empty for the default theme.
QString file(const QString &theme);

struct Loaded
{
    QObject *theme = nullptr;
    // The key of the theme file. Empty for the default theme.
    QString key;
    QString error;
};

// Creates the theme with the given parent. If it can't be loaded, returns the default theme and the error.
Loaded load(QQmlEngine *engine, const Revisions &revisions, const QString &theme, QObject *parent);

} // namespace themes
