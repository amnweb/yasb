#include "addons/web.h"

#include "core/settings.h"
#include "services/common/http.h"

#include <QNetworkAccessManager>

using namespace std::chrono_literals;

namespace {

QByteArray exchange(const QString &url, const std::optional<QByteArray> &json, std::chrono::milliseconds patience)
{
    // A separate one for each thread, because QNetworkAccessManager can't be shared between threads
    QNetworkAccessManager manager;
    QNetworkRequest request{QUrl(url)};
    request.setTransferTimeout(patience);
    request.setRawHeader("User-Agent", QByteArray("YASB-Addons/") + settings::VERSION);
    if (json)
        request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_s);
    const std::unique_ptr<QNetworkReply> reply(json ? manager.post(request, *json) : manager.get(request));
    http::waitFor(*reply);
    if (reply->error() == QNetworkReply::NoError)
        return reply->readAll();
    const int status = http::statusOf(*reply);
    if (status >= 400) {
        const QString reason = reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString();
        throw addons::DownloadError{{u"the server answered %1 %2"_s.arg(status).arg(reason).trimmed()}, status};
    }
    if (reply->error() == QNetworkReply::OperationCanceledError || reply->error() == QNetworkReply::TimeoutError)
        throw addons::DownloadError{{u"the server did not answer in time"_s}};
    if (reply->bytesAvailable() > 0 || status != 0)
        throw addons::DownloadError{{u"the connection to the server broke"_s}};
    qInfo().noquote() << url << "-" << reply->errorString();
    throw addons::DownloadError{{u"could not reach the server"_s}};
}

} // namespace

addons::Web addons::Web::internet()
{
    return {[](const QString &url) { return exchange(url, std::nullopt, 15s); },
            [](const QString &url, const QByteArray &json) { exchange(url, json, 5s); }};
}
