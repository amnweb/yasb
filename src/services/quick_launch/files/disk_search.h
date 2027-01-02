#pragma once

#include "services/quick_launch/files/found_file.h"
#include "services/quick_launch/provider.h"

// Searches file names on all drives without an index. It starts with the folders of the user and then searches every
// drive from the top. Supports the wildcards * and ?. "d: name" or "c:\users\ name" only searches there.
QList<FoundFile> searchDisk(const QString &query, int most, const Cancelled &cancelled);
