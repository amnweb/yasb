#pragma once

#include <QString>

#include <propsys.h>
#include <winrt/base.h>

// Converts strings from Windows APIs to QString
namespace win {

QString text(const winrt::hstring &text);

// Copies a string and frees it with CoTaskMemFree. text may be null.
QString takeText(wchar_t *text);

// Reads a string property. Returns an empty string if it is not set.
QString textProperty(IPropertyStore *store, const PROPERTYKEY &key);

} // namespace win
