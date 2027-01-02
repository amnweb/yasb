#include "services/notifications/toast_images.h"

#include "core/paths.h"
#include "win/text.h"
#include "win/windows.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QUrl>

#include <winrt/Windows.ApplicationModel.h>

namespace {

QString downloadedFile(const QString &url)
{
    QSettings downloads(uR"(HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\PushNotifications\wpnidm)"_s,
                        QSettings::NativeFormat);
    for (const QString &entry : downloads.childGroups()) {
        downloads.beginGroup(entry);
        QString source = downloads.value("Url"_L1).toString();
        const QString file = downloads.value("LocalPath"_L1).toString();
        downloads.endGroup();
        if (source.startsWith("wpnidm:"_L1))
            source.remove(0, 7);
        if (source == url)
            return file;
    }
    return {};
}

// Resolves links and returns the path of the file. Returns an empty string if it isn't on a drive or not inside the
// required folder.
QString existing(const QString &path, const QString &folder = {})
{
    static const QRegularExpression onDrive(uR"(^[A-Za-z]:[\\/])"_s);
    if (!onDrive.match(path).hasMatch())
        return {};
    const QFileInfo file(path);
    if (!file.isFile())
        return {};
    const QString real = file.canonicalFilePath();
    if (!folder.isEmpty() && !paths::isInside(real, QFileInfo(folder).canonicalFilePath()))
        return {};
    return QDir::toNativeSeparators(real);
}

} // namespace

ToastImages ToastImages::ofApp(const QString &appId, const QString &family)
{
    const QString local = qEnvironmentVariable("LOCALAPPDATA");
    ToastImages images{.downloads = local + u"/Microsoft/Windows/Notifications/wpnidm"_s, .downloaded = downloadedFile};
    if (!family.isEmpty()) {
        images.package = [appId] { return packageFolder(appId); };
        images.data = u"%1/Packages/%2/LocalState"_s.arg(local, family);
    }
    return images;
}

QString ToastImages::file(const QString &source) const
{
    // Scheme, host and path
    static const QRegularExpression parts(uR"(^([A-Za-z][A-Za-z0-9+.-]*):(?://([^/?#]*))?([^?#]*))"_s);
    const QRegularExpressionMatch match = parts.match(source);
    const QString scheme = match.captured(1).toLower();
    QString path = QUrl::fromPercentEncoding(match.captured(3).toUtf8());
    path.remove(0, std::ranges::find_if(path, [](QChar letter) { return letter != u'/'; }) - path.begin());

    // A single letter is a drive
    if (scheme.size() == 1)
        return existing(source);
    if (scheme == "file"_L1 && match.captured(2).isEmpty())
        return existing(path);
    if (scheme == "ms-appx"_L1 && package) {
        const QString folder = package();
        return folder.isEmpty() ? QString() : existing(folder + u'/' + path, folder);
    }
    constexpr QLatin1StringView local("local/");
    if (scheme == "ms-appdata"_L1 && !data.isEmpty() && path.startsWith(local, Qt::CaseInsensitive))
        return existing(data + u'/' + path.sliced(local.size()), data);
    // Windows has downloaded this image to show the notification
    if ((scheme == "http"_L1 || scheme == "https"_L1) && downloaded)
        return existing(downloaded(source), downloads);
    return {};
}

QString packageFolder(const QString &appId)
{
    try {
        // The AppInfo of the notification doesn't contain the package, so look it up again
        const auto app = winrt::Windows::ApplicationModel::AppInfo::GetFromAppUserModelId(win::wide(appId));
        return win::text(app.Package().InstalledPath());
    } catch (const winrt::hresult_error &error) {
        qWarning().noquote() << "No folder is known for" << appId << "-" << win::text(error.message());
        return {};
    }
}
