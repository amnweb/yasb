#pragma once

#include <QString>

// Writes .qmlls.ini and .qmllint.ini with the QML import paths for these tools. Returns the error, or an empty string
// on success.
QString writeQmlIni(const QString &folder);
