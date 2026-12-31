#pragma once

// Includes windows.h with the definitions needed by all files and without the min and max macros
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <QString>

namespace win {

// Returns the message for a Windows error code, including its number
QString errorText(DWORD error = GetLastError());

inline const wchar_t *wide(const QString &text)
{
    return reinterpret_cast<const wchar_t *>(text.utf16());
}

// The build number of Windows, for example 22631
int build();

} // namespace win
