#pragma once

#include <QJsonDocument>
#include <QJsonObject>
#include <QWebSocket>
#include <QWebSocketServer>

#include <functional>

namespace testkit {

// A local WebSocket server that replaces a program such as OBS
class FakeServer : public QObject
{
public:
    using Receiver = std::function<void(QWebSocket *client, const QString &text)>;

    explicit FakeServer(Receiver receive, std::function<void(QWebSocket *)> greet = {}, int port = 0)
        : m_server(u"fake"_s, QWebSocketServer::NonSecureMode)
    {
        m_server.listen(QHostAddress::LocalHost, quint16(port));
        connect(&m_server, &QWebSocketServer::newConnection, this,
                [this, receive = std::move(receive), greet = std::move(greet)] {
                    QWebSocket *client = m_server.nextPendingConnection();
                    clients.append(client);
                    connect(client, &QWebSocket::textMessageReceived, this,
                            [receive, client](const QString &text) { receive(client, text); });
                    if (greet)
                        greet(client);
                });
    }
    ~FakeServer() override
    {
        for (QWebSocket *client : std::as_const(clients)) {
            client->disconnect(this);
            client->abort();
        }
    }

    int port() const { return m_server.serverPort(); }
    static void send(QWebSocket *client, const QJsonObject &message)
    {
        client->sendTextMessage(QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact)));
    }
    void sendAll(const QJsonObject &message)
    {
        for (QWebSocket *client : std::as_const(clients))
            send(client, message);
    }

    // Includes clients that have disconnected
    QList<QWebSocket *> clients;

private:
    QWebSocketServer m_server;
};

} // namespace testkit
