#pragma once

#include <QJsonDocument>
#include <QJsonObject>
#include <QSslServer>
#include <QSslSocket>
#include <QUrl>
#include <QUrlQuery>

#include <functional>

namespace testkit {

struct HttpRequest
{
    QString method;
    QUrl url;
    // The names are in lowercase
    QMap<QByteArray, QByteArray> headers;
    QByteArray body;

    QString path() const { return url.path(); }
    QString query(const QString &name) const { return QUrlQuery(url).queryItemValue(name, QUrl::FullyDecoded); }
    QJsonObject json() const { return QJsonDocument::fromJson(body).object(); }
};

struct HttpResponse
{
    int status = 200;
    QByteArray body;
    QList<QByteArray> headers = {};

    static HttpResponse json(const QJsonObject &data, int status = 200)
    {
        return {status, QJsonDocument(data).toJson(QJsonDocument::Compact)};
    }
};

// A local HTTP server for tests. If it has a certificate, it uses HTTPS.
class FakeHttp : public QObject
{
public:
    using Answer = std::function<HttpResponse(const HttpRequest &)>;

    explicit FakeHttp(Answer answer, const QSslConfiguration &tls = {},
                      const QHostAddress &address = QHostAddress::LocalHost)
        : m_secure(!tls.localCertificate().isNull())
        , m_answer(std::move(answer))
        , m_server(m_secure ? new QSslServer(this) : new QTcpServer(this))
    {
        if (m_secure)
            static_cast<QSslServer *>(m_server)->setSslConfiguration(tls);
        m_server->listen(address);
        connect(m_server, &QTcpServer::pendingConnectionAvailable, this, [this] {
            while (QTcpSocket *socket = m_server->nextPendingConnection()) {
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] { read(socket); });
                if (socket->bytesAvailable() > 0)
                    read(socket);
            }
        });
    }

    int port() const { return m_server->serverPort(); }
    QString url(const QString &path = {}) const
    {
        return u"%1://127.0.0.1:%2%3"_s.arg(m_secure ? u"https"_s : u"http"_s).arg(port()).arg(path);
    }

    QList<HttpRequest> requests;

private:
    void read(QTcpSocket *socket)
    {
        QByteArray &data = m_received[socket];
        data += socket->readAll();
        const qsizetype end = data.indexOf("\r\n\r\n");
        if (end < 0)
            return;
        const QList<QByteArray> lines = data.left(end).split('\n');
        const QList<QByteArray> first = lines.first().trimmed().split(' ');
        HttpRequest request{QString::fromLatin1(first.value(0)), QUrl::fromEncoded(first.value(1)), {}, {}};
        for (const QByteArray &line : lines.mid(1))
            request.headers[line.left(line.indexOf(':')).toLower()] = line.mid(line.indexOf(':') + 1).trimmed();
        request.body = data.mid(end + 4);
        if (request.body.size() < request.headers.value("content-length").toInt())
            return;
        m_received.remove(socket);
        requests.append(request);
        const HttpResponse response = m_answer(request);
        // Without a status, the server never responds
        if (response.status == 0)
            return;
        QByteArray text = "HTTP/1.1 " + QByteArray::number(response.status)
                          + " X\r\nConnection: close\r\nContent-Length: " + QByteArray::number(response.body.size())
                          + "\r\n";
        for (const QByteArray &header : response.headers)
            text += header + "\r\n";
        socket->write(text + "\r\n" + response.body);
        socket->disconnectFromHost();
    }

    bool m_secure;
    Answer m_answer;
    QTcpServer *m_server;
    QHash<QTcpSocket *, QByteArray> m_received;
};

} // namespace testkit
