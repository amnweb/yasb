#pragma once

#include "services/quick_launch/files/found_file.h"

#include <QList>

// Whether Windows Search is enabled
bool hasFileIndex();
// Searches file names in the index of Windows Search. Supports the wildcards * and ?. Throws winrt::hresult_error.
QList<FoundFile> searchIndex(const QString &query, int most);
