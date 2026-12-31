#pragma once

#include "core/settings.h"
#include "support/fake_http.h"
#include "support/testing.h"
#include "updater/outside.h"

#include <QCryptographicHash>
#include <QJsonArray>

namespace testkit {

// A fake GitHub with releases of YASB. Nothing is ever installed.
class FakeReleases
{
public:
    FakeReleases()
        : m_http([this](const HttpRequest &request) { return answer(request); })
    {
    }

    updater::Outside outside(const QString &version = u"3.0.0"_s, const QString &channel = u"stable"_s)
    {
        return {.build = updater::Build::from(version, channel),
                .isInstalled = [this] { return isInstalled; },
                .releases = m_http.url(u"/releases"_s),
                .mirror = m_http.url(u"/mirror"_s),
                .downloads = m_http.url(u"/download/"_s),
                .patience = std::chrono::seconds(2),
                .closePrograms =
                    [this] {
                        if (!stillOpen.isEmpty())
                            throw background::Failure{stillOpen};
                    },
                .install =
                    [this](const QString &file) {
                        installed.append(QFileInfo(file).fileName());
                        content = read(file);
                        if (!installFailure.isEmpty())
                            throw background::Failure{installFailure};
                    },
                .showToast = [this](const win::Toast &toast) { toasts.append(toast.message); }};
    }

    static QString architecture()
    {
        return QLatin1StringView(settings::ARCHITECTURE) == "ARM64"_L1 ? u"aarch64"_s : u"x64"_s;
    }

    QJsonObject asset(const QString &name) const
    {
        const QByteArray checksum = QCryptographicHash::hash(installer, QCryptographicHash::Sha256).toHex();
        return {{u"name"_s, name},
                {u"browser_download_url"_s, m_http.url(u"/download/v1/"_s + name)},
                {u"size"_s, installer.size()},
                {u"digest"_s, QString::fromLatin1("sha256:" + checksum)}};
    }

    void addStable(const QString &version, const QString &changelog = {})
    {
        releases[u"/latest"_s] = {{u"tag_name"_s, u'v' + version},
                                  {u"name"_s, u"YASB "_s + version},
                                  {u"body"_s, changelog},
                                  {u"assets"_s, QJsonArray{asset(u"yasb-%1-%2.msi"_s.arg(version, architecture()))}}};
    }

    void addRolling(const QString &channel, const QString &commit)
    {
        releases[u"/tags/"_s + channel] = {
            {u"tag_name"_s, channel},
            {u"name"_s, u"YASB 3.0.0 X (%1)"_s.arg(commit)},
            {u"assets"_s, QJsonArray{asset(u"yasb-%1-%2.msi"_s.arg(channel, architecture()))}}};
    }

    QByteArray installer = QByteArray(200'000, 'x');
    // The key is the path
    QMap<QString, QJsonObject> releases;
    QJsonObject mirror;
    // If it is 0, GitHub responds normally
    int gitHubStatus = 0;
    int downloadStatus = 200;
    // If this is set, it is downloaded instead of the installer
    std::optional<QByteArray> received;

    bool isInstalled = true;
    QString stillOpen;
    QString installFailure;
    QStringList installed;
    QByteArray content;
    QStringList toasts;
    int checks = 0;

private:
    HttpResponse answer(const HttpRequest &request)
    {
        const QString path = request.path();
        if (path == "/mirror"_L1)
            return HttpResponse::json(mirror, mirror.isEmpty() ? 500 : 200);
        if (path.startsWith("/download/"_L1))
            return {downloadStatus, received.value_or(installer)};
        ++checks;
        if (gitHubStatus != 0)
            return {gitHubStatus, "{\"message\": \"API rate limit exceeded\"}"};
        const QJsonObject release = releases.value(path.sliced(9));
        return HttpResponse::json(release, release.isEmpty() ? 404 : 200);
    }

    FakeHttp m_http;
};

} // namespace testkit
