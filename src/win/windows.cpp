#include "win/windows.h"

#include <QOperatingSystemVersion>

QString win::errorText(DWORD error)
{
    return u"%1 (%2)"_s.arg(qt_error_string(int(error)).trimmed()).arg(error);
}

int win::build()
{
    return QOperatingSystemVersion::current().microVersion();
}
