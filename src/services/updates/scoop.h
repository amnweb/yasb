#pragma once

#include "services/updates/update_tools.h"

namespace scoop {

// The path of the Scoop command, or an empty string if it isn't installed
QString program();
updates::Found check();
void install(const QStringList &ids);

// Returns the apps with a new version from the output of "scoop status" as JSON. Apps on hold are left out.
QList<updates::Update> updatesIn(const QByteArray &json);

} // namespace scoop
