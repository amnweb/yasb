#include "cloud/api.h"

#include "core/version.h"
#include "services/common/http.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

using namespace std::chrono_literals;

namespace {

cloud::ApiError errorIn(const QNetworkReply &reply, const QByteArray &answer)
{
    const int status = http::statusOf(reply);
    const QJsonObject error = QJsonDocument::fromJson(answer).object()[u"error"_s].toObject();
    if (!error.isEmpty()) {
        return {{error[u"message"_s].toString(u"Something went wrong"_s)},
                error[u"code"_s].toString(u"server_error"_s),
                status};
    }
    if (status >= 400)
        return {{u"Unexpected server response (%1)"_s.arg(status)}, u"server_error"_s, status};
    // We didn't stop this request ourselves, so a cancelled one means that it timed out
    if (reply.error() == QNetworkReply::OperationCanceledError || reply.error() == QNetworkReply::TimeoutError)
        return {{u"The server did not respond in time"_s}, u"timeout"_s};
    return {{u"Could not reach YASB Cloud. Check your connection."_s}, u"network_error"_s};
}

} // namespace

bool cloud::ApiError::isSignedOut() const
{
    return status == 401 || code == "unauthenticated"_L1 || code == "invalid_credentials"_L1
           || code == "session_expired"_L1;
}

cloud::Api::Api(Session &session, std::stop_token stop)
    : m_session(session)
    , m_stop(std::move(stop))
{
}

QJsonObject cloud::Api::send(const Request &what)
{
    if (m_stop.stop_requested())
        throw background::Cancelled{};
    qDebug().noquote() << what.method << what.path;
    QNetworkRequest request{QUrl(m_session.server().url + u"/v1"_s + what.path)};
    // The timeout is restarted whenever data arrives
    request.setTransferTimeout(what.patience > 0ms ? what.patience : m_session.server().patience);
    request.setRawHeader("User-Agent", QByteArray("YASB-Cloud/") + yasb::VERSION);
    // Never follow a redirect to another server, because it would receive the token
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    if (!what.token.isEmpty())
        request.setRawHeader("Authorization", "Bearer " + what.token.toLatin1());
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      what.upload != nullptr ? u"application/octet-stream"_s : u"application/json"_s);
    std::unique_ptr<QNetworkReply> reply;
    if (what.upload != nullptr) {
        request.setHeader(QNetworkRequest::ContentLengthHeader, what.upload->size());
        reply.reset(m_network.sendCustomRequest(request, what.method, what.upload));
    } else if (what.method == "GET") {
        reply.reset(m_network.get(request));
    } else {
        reply.reset(m_network.sendCustomRequest(
            request, what.method, what.method == "DELETE" ? QByteArray() : QJsonDocument(what.body).toJson()));
    }

    QByteArray answer;
    QString unwritten;
    http::waitFor(*reply, m_stop, [&](const QByteArray &data) {
        if (what.download == nullptr || http::statusOf(*reply) >= 300)
            answer += data;
        else if (what.download->write(data) != data.size())
            unwritten = what.download->errorString();
        return unwritten.isEmpty();
    });
    if (!unwritten.isEmpty())
        throw ApiError{{u"Could not save the download: %1"_s.arg(unwritten)}, u"write_failed"_s};
    if (reply->error() != QNetworkReply::NoError || http::statusOf(*reply) / 100 != 2) {
        const ApiError error = errorIn(*reply, answer);
        // This request fails until the user approves the sign-in, so don't log a warning
        if (what.path != "/device/token"_L1)
            qWarning().noquote() << what.path << "->" << error.status << error.code << reply->errorString();
        throw error;
    }
    return QJsonDocument::fromJson(answer).object();
}

QJsonObject cloud::Api::sendSignedIn(Request request)
{
    request.token = m_session.credentials().accessToken;
    try {
        return send(request);
    } catch (const ApiError &error) {
        // Only forget the sign-in if the server rejects it. A network error doesn't mean that the user was signed out.
        if (error.isSignedOut())
            m_session.refused(request.token);
        throw;
    }
}

QJsonObject cloud::Api::requestSignIn(const QString &device)
{
    return send({.method = "POST", .path = u"/device/code"_s, .body = {{u"device_label"_s, device}}});
}

QJsonObject cloud::Api::pollSignIn(const QString &deviceCode)
{
    return send({.method = "POST", .path = u"/device/token"_s, .body = {{u"device_code"_s, deviceCode}}});
}

void cloud::Api::signOut(const Credentials &credentials)
{
    // Use a short timeout, because nobody waits for the answer and the window may already be closed
    send({.method = "POST", .path = u"/auth/logout"_s, .token = credentials.accessToken, .patience = 5s});
}

cloud::Account cloud::Api::account()
{
    return Account::fromJson(sendSignedIn({.method = "GET", .path = u"/me"_s}));
}

cloud::BackupPage cloud::Api::backups(int offset, const QString &search)
{
    QString path = u"/backups?offset=%1"_s.arg(qMax(0, offset));
    if (!search.isEmpty())
        path += u"&search="_s + QString::fromLatin1(QUrl::toPercentEncoding(search));
    const QJsonObject answer = sendSignedIn({.method = "GET", .path = path});
    BackupPage page{{}, answer[u"total"_s].toInt()};
    for (const QJsonValue backup : answer[u"backups"_s].toArray())
        page.backups.append(Backup::fromJson(backup.toObject()));
    return page;
}

cloud::Backup cloud::Api::backup(const QString &id)
{
    return Backup::fromJson(sendSignedIn({.method = "GET", .path = u"/backups/"_s + id}));
}

void cloud::Api::setNote(const QString &id, const QString &note)
{
    sendSignedIn({.method = "PATCH", .path = u"/backups/"_s + id, .body = {{u"note"_s, note}}});
}

void cloud::Api::remove(const QString &id)
{
    sendSignedIn({.method = "DELETE", .path = u"/backups/"_s + id});
}

QString cloud::Api::share(const QString &id)
{
    return sendSignedIn({.method = "POST", .path = u"/backups/%1/share"_s.arg(id)})[u"url"_s].toString();
}

void cloud::Api::unshare(const QString &id)
{
    sendSignedIn({.method = "DELETE", .path = u"/backups/%1/share"_s.arg(id)});
}

QString cloud::Api::begin(const QJsonObject &description)
{
    const QJsonObject answer = sendSignedIn({.method = "POST", .path = u"/backups"_s, .body = description});
    const QString id = answer[u"backup_id"_s].toString();
    if (id.isEmpty())
        throw ApiError{{u"The server did not say where to put this backup."_s}, u"server_error"_s};
    return id;
}

void cloud::Api::upload(const QString &id, const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        throw ApiError{{u"The backup could not be read for upload: %1"_s.arg(file.errorString())}, u"read_failed"_s};
    sendSignedIn({.method = "PUT", .path = u"/backups/%1/content"_s.arg(id), .upload = &file});
}

void cloud::Api::download(const QString &id, const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        throw ApiError{{u"Could not save the download: %1"_s.arg(file.errorString())}, u"write_failed"_s};
    sendSignedIn({.method = "GET", .path = u"/backups/%1/content"_s.arg(id), .download = &file});
    if (!file.flush())
        throw ApiError{{u"Could not save the download: %1"_s.arg(file.errorString())}, u"write_failed"_s};
}
