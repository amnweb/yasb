#include "updater/update.h"

#include "core/background.h"
#include "core/settings.h"
#include "services/common/http.h"

#include <QCryptographicHash>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QRegularExpression>
#include <QSaveFile>

using background::Failure;
using namespace std::chrono_literals;
using namespace updater;

namespace {

const QString NO_CONNECTION = u"Couldn't reach GitHub. Check your internet connection and try again."_s;

QNetworkRequest requestFor(const QString &url, std::chrono::milliseconds patience)
{
    QNetworkRequest request{QUrl(url)};
    // The timeout is restarted whenever data arrives
    request.setTransferTimeout(patience);
    request.setRawHeader("User-Agent", "YASB Updater");
    return request;
}

// Returns an empty object if GitHub doesn't respond or the rate limit is exceeded
QJsonObject askGitHub(const Outside &outside, const QString &channel, const std::stop_token &stop)
{
    QNetworkAccessManager network;
    const QString path = isRolling(channel) ? u"/tags/"_s + channel : u"/latest"_s;
    const std::unique_ptr<QNetworkReply> reply(network.get(requestFor(outside.releases + path, outside.patience)));
    http::waitFor(*reply, stop);
    const int status = http::statusOf(*reply);
    if (status == 404)
        throw Failure{u"There is no %1 release."_s.arg(channel)};
    if (reply->error() != QNetworkReply::NoError) {
        qInfo().noquote() << "GitHub did not tell of the releases -" << status << reply->errorString();
        return {};
    }
    return QJsonDocument::fromJson(reply->readAll()).object();
}

QJsonObject askMirror(const Outside &outside, const QString &channel, const std::stop_token &stop)
{
    QNetworkAccessManager network;
    const std::unique_ptr<QNetworkReply> reply(network.get(requestFor(outside.mirror, outside.patience)));
    http::waitFor(*reply, stop);
    if (reply->error() != QNetworkReply::NoError) {
        qInfo().noquote() << "YASB's copy of the releases can't be read -" << reply->errorString();
        throw Failure{NO_CONNECTION};
    }
    const QJsonObject all = QJsonDocument::fromJson(reply->readAll()).object();
    if (!isRolling(channel))
        return all[u"stable_release"_s].toObject();
    // Both fields can contain the preview or the dev release, so check the tag
    for (const QString &name : {u"nightly_release"_s, u"dev_release"_s}) {
        const QJsonObject release = all[name].toObject();
        if (release[u"tag_name"_s] == channel)
            return release;
    }
    return {};
}

QJsonObject installerIn(const QJsonObject &release, const QString &channel)
{
    const QString architecture = QLatin1StringView(settings::ARCHITECTURE) == "ARM64"_L1 ? u"aarch64"_s : u"x64"_s;
    for (const QJsonValue value : release[u"assets"_s].toArray()) {
        const QString name = value[u"name"_s].toString().toLower();
        // For example yasb-dev-x64.msi or yasb-3.0.0-x64.msi
        const QString kind = name.section(u'-', 1, -2);
        if (name == u"yasb-%1-%2.msi"_s.arg(kind, architecture)
            && (isRolling(channel) ? kind == channel : !isRolling(kind)))
            return value.toObject();
    }
    throw Failure{u"The %1 release has no installer for %2."_s.arg(channel, QLatin1StringView(settings::ARCHITECTURE))};
}

// Whether the URL is a file of a YASB release. The response could have been modified.
bool isFromYasb(const QString &url, const QString &downloads)
{
    static const QRegularExpression file(uR"(\A(?!\.\.?/)[A-Za-z0-9_.+-]+/[A-Za-z0-9_+-][A-Za-z0-9_.+-]*\.msi\z)"_s);
    return url.startsWith(downloads) && file.match(url.sliced(downloads.size())).hasMatch();
}

} // namespace

bool updater::canUpdate(const Outside &outside)
{
    return outside.build.channel != "pr"_L1 && outside.isInstalled();
}

QString updater::whyNot(const Outside &outside)
{
    return outside.build.channel == "pr"_L1 ? u"Automatic updates are disabled for PR builds."_s
                                            : u"Install YASB to enable automatic updates."_s;
}

Release updater::newestRelease(const Outside &outside, const QString &channel, const std::stop_token &stop)
{
    QJsonObject data = askGitHub(outside, channel, stop);
    if (data.isEmpty())
        data = askMirror(outside, channel, stop);
    if (data.isEmpty())
        throw Failure{u"There is no %1 release."_s.arg(channel)};
    const QJsonObject installer = installerIn(data, channel);
    Release release{.channel = channel,
                    .changelog = data[u"body"_s].toString(),
                    .installerUrl = installer[u"browser_download_url"_s].toString(),
                    .size = installer[u"size"_s].toInteger()};
    if (!isFromYasb(release.installerUrl, outside.downloads)) {
        qWarning().noquote() << "The installer isn't from YASB's GitHub releases:" << release.installerUrl;
        throw Failure{u"The installer isn't from YASB's GitHub releases."_s};
    }
    if (const QString digest = installer[u"digest"_s].toString(); digest.startsWith("sha256:"_L1))
        release.checksum = digest.sliced(7).toLatin1().toLower();
    if (isRolling(channel)) {
        // For example YASB 3.0.0 Dev (f9332be4)
        static const QRegularExpression commit(uR"(\(([a-f0-9]+)\))"_s);
        release.version = commit.match(data[u"name"_s].toString()).captured(1);
    } else {
        static const QRegularExpression number(uR"(\A[vV]?(\d.*)\z)"_s);
        release.version = number.match(data[u"tag_name"_s].toString()).captured(1);
    }
    if (release.version.isEmpty())
        throw Failure{u"The %1 release doesn't say which version it is."_s.arg(channel)};
    return release;
}

std::optional<Release> updater::findUpdate(const Outside &outside, const std::stop_token &stop)
{
    Release release = newestRelease(outside, outside.build.channel, stop);
    if (!release.isNewerThan(outside.build))
        return std::nullopt;
    return release;
}

QString updater::download(const Release &release, const Progress &progress, const std::stop_token &stop)
{
    const QDir folder(QDir::tempPath() + u"/yasb-updates"_s);
    folder.mkpath(u"."_s);
    // Delete installers of previous updates
    for (const QString &old : folder.entryList({u"*.msi"_s}, QDir::Files))
        QFile::remove(folder.filePath(old));

    // QSaveFile only creates the file when the download is complete
    QSaveFile file(folder.filePath(release.installerName()));
    if (!file.open(QIODevice::WriteOnly))
        throw Failure{u"Could not save the installer: "_s + file.errorString()};
    QNetworkAccessManager network;
    const std::unique_ptr<QNetworkReply> reply(network.get(requestFor(release.installerUrl, 30s)));
    QCryptographicHash checksum(QCryptographicHash::Sha256);
    qint64 received = 0;
    int percent = -2;
    http::waitFor(*reply, stop, [&](const QByteArray &data) {
        const qint64 length = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
        const qint64 total = release.size > 0 ? release.size : length;
        received += data.size();
        checksum.addData(data);
        const int now = total > 0 ? int(std::min<qint64>(received * 100 / total, 100)) : -1;
        if (std::exchange(percent, now) != now)
            progress(now);
        return file.write(data) == data.size();
    });
    if (file.error() != QFileDevice::NoError)
        throw Failure{u"Could not save the installer: "_s + file.errorString()};
    if (const int status = http::statusOf(*reply); status >= 400)
        throw Failure{u"GitHub answered with an error (%1)."_s.arg(status)};
    if (reply->error() != QNetworkReply::NoError) {
        qWarning().noquote() << "The installer could not be downloaded -" << reply->errorString();
        throw Failure{received > 0 ? u"The connection was lost. Try again."_s : NO_CONNECTION};
    }
    if (received == 0 || (release.size > 0 && received != release.size)
        || (!release.checksum.isEmpty() && checksum.result().toHex() != release.checksum))
        throw Failure{u"The downloaded installer is damaged. Try again."_s};
    if (!file.commit())
        throw Failure{u"Could not save the installer: "_s + file.errorString()};
    return file.fileName();
}
