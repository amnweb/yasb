#include "services/user/user.h"

#include "win/system/process.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>

#define SECURITY_WIN32
#include <security.h>

namespace {

QString accountName(EXTENDED_NAME_FORMAT format)
{
    wchar_t text[1024];
    ULONG size = ULONG(std::size(text));
    return GetUserNameExW(format, text, &size) ? QString::fromWCharArray(text, size) : QString();
}

// Returns information about the user of the current process
QByteArray tokenInformation(TOKEN_INFORMATION_CLASS kind)
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return {};
    DWORD size = 0;
    GetTokenInformation(token, kind, nullptr, 0, &size);
    QByteArray data(size, '\0');
    if (!GetTokenInformation(token, kind, data.data(), size, &size))
        data.clear();
    CloseHandle(token);
    return data;
}

// This is also true if YASB isn't running as administrator
bool isAdministrator()
{
    const QByteArray data = tokenInformation(TokenGroups);
    if (data.isEmpty())
        return false;
    const auto *groups = reinterpret_cast<const TOKEN_GROUPS *>(data.constData());
    return std::any_of(groups->Groups, groups->Groups + groups->GroupCount, [](const SID_AND_ATTRIBUTES &group) {
        return IsWellKnownSid(group.Sid, WinBuiltinAdministratorsSid) != FALSE;
    });
}

QString readName()
{
    if (const QString name = accountName(NameDisplay); !name.isEmpty())
        return name;
    return qEnvironmentVariable("USERNAME");
}

QString readEmail()
{
    if (const QString name = accountName(NameUserPrincipal); !name.isEmpty())
        return name;
    // The email address of a Microsoft account is the name of a key
    const QSettings accounts(uR"(HKEY_CURRENT_USER\Software\Microsoft\IdentityCRL\UserExtendedProperties)"_s,
                             QSettings::NativeFormat);
    return accounts.childGroups().value(0);
}

QUrl readPicture()
{
    // Image32 to Image1080 contain the paths of the profile picture in these sizes
    const QSettings pictures(uR"(HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Windows\CurrentVersion\AccountPicture\Users\)"_s
                                 + win::userSid(),
                             QSettings::NativeFormat);
    int largest = 0;
    QString path;
    for (const QString &key : pictures.childKeys()) {
        const int size = key.startsWith(u"Image"_s) ? key.sliced(5).toInt() : 0;
        if (const QString file = pictures.value(key).toString(); size > largest && QFileInfo(file).isFile()) {
            largest = size;
            path = file;
        }
    }
    if (path.isEmpty())
        path = qEnvironmentVariable("ProgramData", u"C:\\ProgramData"_s)
               + u"/Microsoft/User Account Pictures/user-192.png"_s;
    return QFileInfo(path).isFile() ? QUrl::fromLocalFile(QDir::fromNativeSeparators(path)) : QUrl();
}

} // namespace

QString User::name() const
{
    static const QString name = readName();
    return name;
}

QString User::email() const
{
    static const QString email = readEmail();
    return email;
}

QString User::accountType() const
{
    static const bool administrator = isAdministrator();
    return administrator ? u"Administrator"_s : u"Standard User"_s;
}

QUrl User::picture() const
{
    static const QUrl picture = readPicture();
    return picture;
}
