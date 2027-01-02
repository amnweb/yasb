#include "win/system/data_protection.h"

#include "win/windows.h"

#include <QDebug>

#include <dpapi.h>

namespace {

DATA_BLOB blobOf(const QByteArray &data)
{
    return {DWORD(data.size()), reinterpret_cast<BYTE *>(const_cast<char *>(data.constData()))};
}

QByteArray taken(BOOL worked, DATA_BLOB &blob)
{
    if (!worked) {
        qWarning().noquote() << "Windows could not protect or read protected data -" << win::errorText();
        return {};
    }
    const QByteArray data(reinterpret_cast<const char *>(blob.pbData), blob.cbData);
    SecureZeroMemory(blob.pbData, blob.cbData);
    LocalFree(blob.pbData);
    return data;
}

} // namespace

QByteArray win::protectData(const QByteArray &data, const QByteArray &purpose)
{
    DATA_BLOB in = blobOf(data), entropy = blobOf(purpose), out{};
    const BOOL worked = CryptProtectData(&in, nullptr, &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out);
    return taken(worked, out);
}

QByteArray win::unprotectData(const QByteArray &data, const QByteArray &purpose)
{
    DATA_BLOB in = blobOf(data), entropy = blobOf(purpose), out{};
    const BOOL worked = CryptUnprotectData(&in, nullptr, &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out);
    return taken(worked, out);
}
