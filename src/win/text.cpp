#include "win/text.h"

#include <propidl.h>

QString win::text(const winrt::hstring &text)
{
    return QString::fromWCharArray(text.data(), qsizetype(text.size()));
}

QString win::takeText(wchar_t *text)
{
    const QString copy = QString::fromWCharArray(text);
    CoTaskMemFree(text);
    return copy;
}

QString win::textProperty(IPropertyStore *store, const PROPERTYKEY &key)
{
    PROPVARIANT value;
    PropVariantInit(&value);
    QString text;
    if (SUCCEEDED(store->GetValue(key, &value)) && value.vt == VT_LPWSTR)
        text = QString::fromWCharArray(value.pwszVal);
    PropVariantClear(&value);
    return text;
}
