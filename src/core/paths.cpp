#include "core/paths.h"

#include "core/settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

#include <windows.h>

QString settings::docsUrl()
{
    const bool stable = QLatin1StringView(CHANNEL) == "stable"_L1;
    return u"https://docs.yasb.dev/%1"_s.arg(stable ? u"latest"_s : u"preview"_s);
}

namespace paths {

namespace {

// The folder with this name next to an installed program, or the given one during development. inside is a
// subfolder it must contain.
QString installedOr(const QString &name, const QString &inside, const char *development)
{
    const QString installed = programDir() + u'/' + name;
    return QFileInfo(installed + u'/' + inside).isDir() ? installed : QString::fromUtf8(development);
}

} // namespace

QString programDir()
{
    // Use the Windows API, because QCoreApplication only knows this after the application object has been created
    static const QString folder = [] {
        std::wstring path(32768, L'\0');
        path.resize(GetModuleFileNameW(nullptr, path.data(), DWORD(path.size())));
        return QFileInfo(QDir::fromNativeSeparators(QString::fromStdWString(path))).path();
    }();
    return folder;
}

QString qmlDir()
{
    return u":/qt/qml"_s;
}

QUrl url(const QString &path)
{
    return path.startsWith(u':') ? QUrl(u"qrc"_s + path) : QUrl::fromLocalFile(path);
}

bool isInstalled()
{
    return assetsDir() == programDir() + u"/assets"_s;
}

QString librariesDir()
{
    return programDir() + u"/lib"_s;
}

QString qmlModulesDir()
{
    static const QString folder = installedOr(u"qml"_s, u"Yasb"_s, YASB_BUILT_QML);
    return folder;
}

QString assetsDir()
{
    static const QString folder = installedOr(u"assets"_s, u"images"_s, YASB_SOURCE_ASSETS);
    return folder;
}

QString appIcon()
{
    return assetsDir() + u"/images/app_icon.png"_s;
}

QString appIconTransparent()
{
    return assetsDir() + u"/images/app_icon_transparent.png"_s;
}

QString configDir()
{
    const QString set = qEnvironmentVariable("YASB_CONFIG_HOME");
    return QDir::cleanPath(set.isEmpty() ? QDir::homePath() + u"/.config/yasb"_s : QDir::fromNativeSeparators(set));
}

QString configFile()
{
    return configDir() + u"/config.yaml"_s;
}

QString logFile()
{
    return configDir() + u"/yasb.log"_s;
}

QString widgetsDir()
{
    return configDir() + u"/widgets"_s;
}

QString layoutsDir()
{
    return configDir() + u"/layouts"_s;
}

QString themesDir()
{
    return configDir() + u"/themes"_s;
}

QString appData(const QString &file)
{
    const QString folder = QDir::fromNativeSeparators(qEnvironmentVariable("LOCALAPPDATA")) + u"/YASB"_s;
    const QString path = file.isEmpty() ? folder : folder + u'/' + file;
    QDir().mkpath(file.isEmpty() ? folder : QFileInfo(path).path());
    return path;
}

QString key(const QString &path)
{
    return QDir::cleanPath(QDir(path).absolutePath()).toLower();
}

QString onDisk(const QString &path)
{
    // Look up every part separately. Resolving the whole path would also follow links, but changes in a linked config
    // folder are reported with the path of the link.
    const QStringList names = QDir::cleanPath(QDir(path).absolutePath()).split(u'/');
    // The drive, or \\server\share
    const qsizetype root = path.startsWith(u"//"_s) || path.startsWith(u"\\\\"_s) ? 4 : 1;
    QString real = names.first(std::min(root, names.size())).join(u'/');
    for (qsizetype index = root; index < names.size(); ++index) {
        const QString next = real + u'/' + names[index];
        WIN32_FIND_DATAW found;
        const HANDLE search = FindFirstFileW(reinterpret_cast<const wchar_t *>(next.utf16()), &found);
        if (search == INVALID_HANDLE_VALUE)
            return path;
        FindClose(search);
        real += u'/' + QString::fromWCharArray(found.cFileName);
    }
    return real;
}

bool isInside(const QString &path, const QString &folder)
{
    const QString inner = key(path), outer = key(folder);
    return inner == outer || inner.startsWith(outer.endsWith(u'/') ? outer : outer + u'/');
}

} // namespace paths
