#pragma once

#include "cloud/models.h"
#include "cloud/session.h"
#include "core/background.h"

#include <QNetworkAccessManager>

#include <stop_token>

class QFile;

namespace cloud {

struct ApiError : background::Failure
{
    // The error code of the server, or network_error, timeout or server_error
    QString code;
    int status = 0;

    // The session was ended on this PC or on the website
    bool isSignedOut() const;
};

// The API of the YASB Cloud server. It can only be used on the thread that created it, and not on the GUI thread,
// because all functions block. They throw ApiError, or background::Cancelled if a stop is requested. If the server
// rejects the sign-in, it is deleted.
class Api
{
public:
    explicit Api(Session &session, std::stop_token stop = {});

    Session &session() const { return m_session; }
    const std::stop_token &stop() const { return m_stop; }

    // requestSignIn returns the code that the user has to approve in the browser. Then pollSignIn returns the sign-in,
    // or throws authorization_pending as long as the user hasn't approved it.
    QJsonObject requestSignIn(const QString &device);
    QJsonObject pollSignIn(const QString &deviceCode);
    // Also ends the session on the server
    void signOut(const Credentials &credentials);

    Account account();
    // Returns up to 50 backups starting at offset, sorted from newest to oldest
    BackupPage backups(int offset = 0, const QString &search = {});
    // id can also be the first 12 characters of the ID
    Backup backup(const QString &id);
    void setNote(const QString &id, const QString &note);
    void remove(const QString &id);
    // Returns the link
    QString share(const QString &id);
    void unshare(const QString &id);

    // Creates a backup and returns its ID. The data has to be uploaded next.
    QString begin(const QJsonObject &description);
    void upload(const QString &id, const QString &file);
    void download(const QString &id, const QString &file);

private:
    struct Request
    {
        QByteArray method;
        QString path;
        QJsonObject body = {};
        QString token = {};
        // If set, this file is sent instead of the body
        QFile *upload = nullptr;
        // If set, the response is written to this file
        QFile *download = nullptr;
        std::chrono::milliseconds patience = {};
    };
    QJsonObject send(const Request &request);
    // Sends a request with the token of the current user
    QJsonObject sendSignedIn(Request request);

    Session &m_session;
    std::stop_token m_stop;
    QNetworkAccessManager m_network;
};

} // namespace cloud
