#pragma once

#include "core/paths.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

// Reads the object in a JSON file. Returns an empty object if the file doesn't exist. If it can't be read, a warning is
// logged.
QJsonObject readJson(const QString &path);
// The same for a file that contains an array
QJsonArray readJsonArray(const QString &path);
// Writes the file completely or not at all. Errors are logged.
bool writeJson(const QString &path, const QJsonDocument &data);
inline bool writeJson(const QString &path, const QJsonObject &data)
{
    return writeJson(path, QJsonDocument(data));
}
