#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>

#include <chrono>
#include <mutex>

namespace cloud {

inline constexpr char WEBSITE_URL[] = "https://cloud.yasb.dev";
inline constexpr char API_URL[] = "https://cloud-api.yasb.dev";

// %LOCALAPPDATA%\YASB\cloud, or a file in it
QString dataPath(const QString &file = {});

struct Server
{
    QString url = QString::fromLatin1(API_URL);
    // How long to wait without receiving any data
    std::chrono::milliseconds patience = std::chrono::seconds(15);
    // How often to ask whether the user approved the sign-in
    std::chrono::milliseconds pollInterval = std::chrono::seconds(3);
};

struct Credentials
{
    QString accessToken;
    QString deviceToken;
    QString email;
    QString userId;
    // The key that encrypts the backups
    QByteArray masterKey;

    bool isComplete() const { return !accessToken.isEmpty() && !masterKey.isEmpty(); }
};

// The sign-in of the current user. It is stored encrypted, so only this Windows user can read it. Can be used from any
// thread.
class Session
{
public:
    explicit Session(Server server = {});

    const Server &server() const { return m_server; }
    Credentials credentials() const;

    // Loads the saved sign-in. Returns whether a user is signed in.
    bool load();
    // Saves the sign-in sent by the server. Returns false and changes nothing if a value is missing.
    bool signIn(const QJsonObject &answer);
    void signOut();
    // Deletes the sign-in if it still uses this token. The user may have signed in again since the server rejected it.
    void refused(const QString &accessToken);

private:
    void forget();
    void save() const;

    const Server m_server;
    mutable std::mutex m_mutex;
    Credentials m_credentials;
};

} // namespace cloud
