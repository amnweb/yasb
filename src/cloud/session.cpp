#include "cloud/session.h"

#include "core/files.h"
#include "core/paths.h"
#include "win/system/data_protection.h"

#include <QDebug>
#include <QFile>
#include <QJsonDocument>

namespace {

constexpr int KEY_SIZE = 32;

const QString TOKENS = u"session.bin"_s, KEY = u"vault.bin"_s;

// Windows only decrypts the data if the purpose is the same. Changing it makes all saved sign-ins unreadable, so it
// contains a version number.
constexpr char TOKENS_PURPOSE[] = "yasb.cloud.session.v1", KEY_PURPOSE[] = "yasb.cloud.vault.v1";

QByteArray readProtected(const QString &file, const QByteArray &purpose)
{
    const QString path = cloud::dataPath(file);
    if (!QFile::exists(path))
        return {};
    try {
        const QByteArray data = files::read(path);
        // If the file can't be deleted when signing out, it is left empty
        return data.isEmpty() ? data : win::unprotectData(data, purpose);
    } catch (const background::Failure &failure) {
        qWarning().noquote() << "Could not read the sign-in -" << failure.text;
        return {};
    }
}

} // namespace

QString cloud::dataPath(const QString &file)
{
    const QString path = paths::appData(u"cloud/"_s + file);
    return file.isEmpty() ? path.chopped(1) : path;
}

cloud::Session::Session(Server server)
    : m_server(std::move(server))
{
}

cloud::Credentials cloud::Session::credentials() const
{
    const std::lock_guard lock(m_mutex);
    return m_credentials;
}

bool cloud::Session::load()
{
    const std::lock_guard lock(m_mutex);
    const QByteArray tokens = readProtected(TOKENS, TOKENS_PURPOSE);
    const QJsonObject data = QJsonDocument::fromJson(tokens).object();
    m_credentials = {data[u"access_token"_s].toString(), data[u"device_token"_s].toString(),
                     data[u"email"_s].toString(), data[u"user_id"_s].toString(), readProtected(KEY, KEY_PURPOSE)};
    if (m_credentials.isComplete())
        return true;
    // Without the key the user would be signed in but could not decrypt any backups, so ignore the tokens
    if (!tokens.isEmpty())
        forget();
    m_credentials = {};
    return false;
}

bool cloud::Session::signIn(const QJsonObject &answer)
{
    const std::lock_guard lock(m_mutex);
    Credentials fresh = m_credentials;
    const QJsonObject user = answer[u"user"_s].toObject();
    fresh.accessToken = answer[u"access_token"_s].toString();
    // Some responses don't contain these values, so keep the old ones
    fresh.deviceToken = answer[u"device_token"_s].toString(fresh.deviceToken);
    fresh.email = user[u"email"_s].toString(fresh.email);
    fresh.userId = user[u"id"_s].toString(fresh.userId);
    if (const QString key = answer[u"master_key"_s].toString(); !key.isEmpty())
        fresh.masterKey = QByteArray::fromBase64(key.toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
    if (!fresh.isComplete() || fresh.masterKey.size() != KEY_SIZE)
        return false;
    m_credentials = fresh;
    save();
    return true;
}

void cloud::Session::signOut()
{
    const std::lock_guard lock(m_mutex);
    forget();
}

void cloud::Session::refused(const QString &accessToken)
{
    const std::lock_guard lock(m_mutex);
    if (m_credentials.accessToken == accessToken)
        forget();
}

void cloud::Session::forget()
{
    m_credentials = {};
    for (const QString &name : {TOKENS, KEY}) {
        QFile file(dataPath(name));
        // The automatic backup may have opened the file. In that case it can't be deleted, but its content can be
        // removed.
        if (file.exists() && !file.remove() && !file.open(QIODevice::WriteOnly | QIODevice::Truncate))
            qWarning().noquote() << "Could not delete" << file.fileName() << "-" << file.errorString();
    }
}

void cloud::Session::save() const
{
    const QJsonObject tokens{{u"access_token"_s, m_credentials.accessToken},
                             {u"device_token"_s, m_credentials.deviceToken},
                             {u"email"_s, m_credentials.email},
                             {u"user_id"_s, m_credentials.userId}};
    try {
        files::write(dataPath(TOKENS), win::protectData(QJsonDocument(tokens).toJson(), TOKENS_PURPOSE));
        files::write(dataPath(KEY), win::protectData(m_credentials.masterKey, KEY_PURPOSE));
    } catch (const background::Failure &failure) {
        // Not critical, the user only has to sign in again next time
        qWarning().noquote() << "Could not save the sign-in -" << failure.text;
    }
}
