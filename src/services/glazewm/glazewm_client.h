#pragma once

#include <QJsonObject>
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QWebSocket>

#include <optional>

// A connection to GlazeWM that sends a query, and repeats it after certain events. It reconnects if the connection is
// lost or when GlazeWM is started.
class GlazewmClient : public QObject
{
    Q_OBJECT

public:
    struct Key
    {
        QString server;
        // The types of events, separated by spaces
        QString events;
        // For example query monitors
        QString question;

        auto operator<=>(const Key &) const = default;
    };

    explicit GlazewmClient(const Key &key);
    ~GlazewmClient() override;

    bool isConnected() const { return m_socket.state() == QAbstractSocket::ConnectedState; }
    // The last response of GlazeWM. Empty while there is no connection.
    const std::optional<QJsonObject> &answer() const { return m_answer; }
    // For example focus --workspace 1
    void command(const QString &command);

Q_SIGNALS:
    void connectionChanged();
    void answered();

private:
    void connectToServer();
    void stateChanged(QAbstractSocket::SocketState state);
    void failed(QAbstractSocket::SocketError error);
    void read(const QString &message);

    QUrl m_url;
    QString m_events;
    QString m_question;
    std::optional<QJsonObject> m_answer;
    QTimer m_retry;
    QTimer m_timeout;
    QTimer m_ask;
    QWebSocket m_socket;
};
