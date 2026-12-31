#pragma once

#include "app/bar_process.h"

#include <QByteArray>
#include <QMap>
#include <QString>

namespace addons {

// Saves the user's config as a ZIP file named after backupId next to the config folder, and then replaces it with
// files. Returns the path of the ZIP file. Throws background::Failure and restores the old config if something fails.
// The bar is stopped in the meantime. .env, .git and YASB's log are not touched.
QString replaceConfig(const QMap<QString, QByteArray> &files, const QString &backupId, const BarProcess &bar);

} // namespace addons
