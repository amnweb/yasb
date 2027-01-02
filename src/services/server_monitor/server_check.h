#pragma once

#include "services/server_monitor/server.h"

#include <QElapsedTimer>
#include <QObject>

#include <optional>

class QNetworkAccessManager;
class QNetworkReply;

// The result of a check
struct ServerStatus
{
    // The server has responded and didn't return a server error (HTTP 500 and above)
    bool online = false;
    // In ms
    std::optional<int> responseTime;
    std::optional<int> responseCode;
    // The number of days until the certificate expires
    std::optional<int> sslDays;
};

struct ServerCheckOptions
{
    // Whether a server with an invalid certificate counts as offline
    bool sslVerify = true;
    // Whether to check when certificates expire
    bool sslCheck = true;
    // In seconds
    int timeout = 5;

    auto operator<=>(const ServerCheckOptions &) const = default;
};

// Checks one server over a new connection. Deleting the object aborts the request.
class ServerCheck : public QObject
{
    Q_OBJECT

public:
    ServerCheck(const QString &url, const ServerCheckOptions &options);

    void start();

Q_SIGNALS:
    void finished(const ServerStatus &status);

private:
    void readAnswer();
    void finish();

    const ServerCheckOptions m_options;
    const QUrl m_url;
    ServerStatus m_status;
    QElapsedTimer m_time;
    QNetworkAccessManager *m_network = nullptr;
    QNetworkReply *m_reply = nullptr;
    bool m_done = false;
};
