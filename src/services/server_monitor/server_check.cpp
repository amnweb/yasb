#include "services/server_monitor/server_check.h"

#include "services/common/http.h"

#include <QDateTime>
#include <QNetworkAccessManager>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QTimer>

#include <chrono>

ServerCheck::ServerCheck(const QString &url, const ServerCheckOptions &options)
    : m_options(options)
    , m_url(url, QUrl::StrictMode)
{
}

void ServerCheck::start()
{
    const QString scheme = m_url.scheme();
    if (!m_url.isValid() || (scheme != u"http" && scheme != u"https") || m_url.host().isEmpty() || m_url.port() == 0) {
        QTimer::singleShot(0, this, &ServerCheck::finish);
        return;
    }
    QNetworkRequest request(m_url);
    request.setRawHeader("User-Agent", "YASB Server Monitor");
    request.setTransferTimeout(std::chrono::seconds(m_options.timeout));
    // Redirects from https to http are allowed as well, because this only checks whether the server responds
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::UserVerifiedRedirectPolicy);
    // Use a separate manager, so that the measured time always includes establishing the connection
    m_network = new QNetworkAccessManager(this);
    m_time.start();
    m_reply = m_network->get(request);
    connect(m_reply, &QNetworkReply::redirected, m_reply, &QNetworkReply::redirectAllowed);
    if (!m_options.sslVerify)
        connect(m_reply, &QNetworkReply::sslErrors, m_reply, [this] { m_reply->ignoreSslErrors(); });
    // Stop at the first data, because the content isn't needed and can be large
    connect(m_reply, &QNetworkReply::readyRead, this, &ServerCheck::readAnswer);
    connect(m_reply, &QNetworkReply::finished, this, &ServerCheck::readAnswer);
}

void ServerCheck::readAnswer()
{
    if (m_done)
        return;
    if (const int code = http::statusOf(*m_reply); code != 0) {
        m_status.responseTime = int(m_time.elapsed());
        m_status.responseCode = code;
        m_status.online = code < 500;
        const bool secure = m_url.scheme() == u"https" && m_reply->url().scheme() == u"https";
        const QSslCertificate certificate = m_reply->sslConfiguration().peerCertificate();
        if (m_status.online && m_options.sslCheck && secure && !certificate.isNull()) {
            constexpr double DAY = 24 * 60 * 60;
            const qint64 left = QDateTime::currentDateTimeUtc().secsTo(certificate.expiryDate());
            m_status.sslDays = int(std::floor(double(left) / DAY));
        }
    }
    finish();
}

void ServerCheck::finish()
{
    m_done = true;
    if (m_reply != nullptr)
        m_reply->abort();
    emit finished(m_status);
}
