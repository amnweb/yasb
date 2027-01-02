#include "services/github/github_sign_in.h"

#include "services/common/http.h"
#include "services/github/github_api.h"

#include <QJsonDocument>
#include <QTimer>
#include <QUrlQuery>

namespace {

const QString CLIENT_ID = u"Ov23li0KAXuxNzbEl9Jy"_s;
constexpr int TIMEOUT = 15'000;
constexpr int SHORTEST_INTERVAL = 5;
// The interval is increased by this if GitHub answers that the requests are too fast
constexpr int SLOW_DOWN = 5;

std::chrono::milliseconds second{1000};

QString networkError()
{
    return u"Network error.\nCheck your internet connection."_s;
}

} // namespace

void GitHubSignIn::setSecond(std::chrono::milliseconds length)
{
    second = length;
}

void GitHubSignIn::start()
{
    if (m_busy)
        return;
    ++m_session;
    m_busy = true;
    emit changed();
    post(u"/login/device/code"_s, {{u"scope"_s, u"notifications"_s}}, [this](const http::Reply &reply) {
        if (!reply.error.isEmpty()) {
            qWarning().noquote() << "Could not start the sign-in to GitHub -" << reply.error;
            return fail(
                reply.status == 0
                    ? networkError()
                    : u"GitHub returned HTTP %1.\nDetails: %2"_s.arg(reply.status).arg(QString::fromUtf8(reply.body)));
        }
        const QJsonObject answer = QJsonDocument::fromJson(reply.body).object();
        m_deviceCode = answer[u"device_code"].toString();
        if (m_deviceCode.isEmpty())
            return fail(answer[u"error_description"].toString(u"Could not start GitHub sign-in."_s));
        m_code = answer[u"user_code"].toString();
        m_page = QUrl(answer[u"verification_uri"].toString());
        m_interval = std::max(answer[u"interval"].toInt(), SHORTEST_INTERVAL);
        emit changed();
        pollLater();
    });
}

void GitHubSignIn::cancel()
{
    if (m_busy)
        finish();
}

void GitHubSignIn::post(const QString &path, const QList<std::pair<QString, QString>> &fields,
                        std::function<void(const http::Reply &)> done)
{
    QUrlQuery form{{u"client_id"_s, CLIENT_ID}};
    for (const auto &[name, value] : fields)
        form.addQueryItem(name, QString::fromLatin1(QUrl::toPercentEncoding(value)));
    QNetworkRequest request(QUrl(github::webServer() + path));
    request.setTransferTimeout(TIMEOUT);
    request.setRawHeader("Accept", "application/json");
    request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/x-www-form-urlencoded"_s);
    http::send(this, "POST", request, form.toString(QUrl::FullyEncoded).toLatin1(),
               [this, session = m_session, done = std::move(done)](const http::Reply &reply) {
                   if (session == m_session)
                       done(reply);
               });
}

void GitHubSignIn::pollLater()
{
    QTimer::singleShot(m_interval * second, this, [this, session = m_session] {
        if (session == m_session)
            poll();
    });
}

void GitHubSignIn::poll()
{
    post(u"/login/oauth/access_token"_s,
         {{u"device_code"_s, m_deviceCode}, {u"grant_type"_s, u"urn:ietf:params:oauth:grant-type:device_code"_s}},
         [this](const http::Reply &reply) {
             if (!reply.error.isEmpty()) {
                 qWarning().noquote() << "The sign-in to GitHub failed -" << reply.error;
                 return fail(networkError());
             }
             const QJsonObject answer = QJsonDocument::fromJson(reply.body).object();
             const QString error = answer[u"error"].toString(), token = answer[u"access_token"].toString();
             if (error == u"expired_token")
                 return fail(u"Device code expired.\nPlease try again."_s);
             if (error == u"access_denied")
                 return fail(u"Authorization was denied."_s);
             if (!error.isEmpty() && error != u"authorization_pending" && error != u"slow_down")
                 return fail(u"Authorization failed: "_s + error);
             if (!token.isEmpty()) {
                 finish();
                 emit succeeded(token);
                 return;
             }
             if (error == u"slow_down")
                 m_interval += SLOW_DOWN;
             pollLater();
         });
}

void GitHubSignIn::finish()
{
    ++m_session;
    m_busy = false;
    m_code.clear();
    m_page.clear();
    m_deviceCode.clear();
    emit changed();
}

void GitHubSignIn::fail(const QString &error)
{
    finish();
    emit failed(error);
}
