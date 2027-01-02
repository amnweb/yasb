#pragma once

#include "addons/installer.h"
#include "core/zip_file.h"
#include "support/testing.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>

namespace testkit {

const QString RAW = u"https://raw.githubusercontent.com/amnweb/yasb-addons/main/"_s;
const QString MIRROR = u"https://api.yasb.dev/addons/"_s;

inline QByteArray toJson(const QJsonObject &object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

// A fake internet that maps URLs to files. Can be used on any thread.
class FakeWeb
{
public:
    addons::Web web()
    {
        return {[this](const QString &url) {
                    const std::lock_guard lock(m_mutex);
                    m_asked.append(url);
                    if (m_offline || (m_githubBlocked && !url.startsWith(MIRROR)))
                        throw addons::DownloadError{{u"could not reach the server"_s}};
                    if (!m_files.contains(url))
                        throw addons::DownloadError{{u"the server answered 404 Not Found"_s}, 404};
                    return m_files[url];
                },
                [this](const QString &url, const QByteArray &json) {
                    const std::lock_guard lock(m_mutex);
                    m_posts.append(url + u' ' + QString::fromUtf8(json));
                }};
    }

    void put(const QString &url, const QByteArray &data)
    {
        const std::lock_guard lock(m_mutex);
        m_files[url] = data;
    }
    void putIndex(const QJsonObject &index) { put(RAW + u"index.json"_s, toJson(index)); }
    void setOffline(bool offline)
    {
        const std::lock_guard lock(m_mutex);
        m_offline = offline;
    }
    // Makes GitHub unreachable. The mirror of YASB has the same files.
    void blockGithub()
    {
        const std::lock_guard lock(m_mutex);
        m_githubBlocked = true;
        for (const QString &url : m_files.keys()) {
            if (url.startsWith(RAW))
                m_files[MIRROR + url.sliced(RAW.size())] = m_files[url];
        }
    }
    QStringList takeAsked()
    {
        const std::lock_guard lock(m_mutex);
        return std::exchange(m_asked, {});
    }
    QStringList takePosts()
    {
        const std::lock_guard lock(m_mutex);
        return std::exchange(m_posts, {});
    }

    // Publishes versions of an addon, and an index.json that only contains this addon
    void publish(const QString &id, const QString &type, const QList<int> &versions)
    {
        const QString login = id.section(u'.', 0, 0), name = id.section(u'.', 1);
        const QString file = name.left(1).toUpper() + name.sliced(1) + u".qml"_s;
        QJsonArray releases;
        for (const int version : versions) {
            const QByteArray zip = zip::make({{file, u"// v%1\n"_s.arg(version).toUtf8()},
                                              {u"icons/a.svg"_s, "<svg/>"},
                                              {u"manifest.json"_s, toJson({{u"id"_s, id}, {u"version"_s, version}})}});
            put(u"%1%2s/%3/%4/%5/%4.zip"_s.arg(RAW, type, login, name).arg(version), zip);
            releases.append(QJsonObject{
                {u"version"_s, version},
                {u"released"_s, u"2026-01-%1"_s.arg(version, 2, 10, u'0')},
                {u"sha256"_s, QString::fromLatin1(QCryptographicHash::hash(zip, QCryptographicHash::Sha256).toHex())}});
        }
        m_entry = {{u"id"_s, id},
                   {u"type"_s, type},
                   {u"author"_s, login},
                   {u"title"_s, name},
                   {u"description"_s, u"A "_s + type},
                   {u"versions"_s, releases}};
        putIndex({{u"addons"_s, QJsonArray{m_entry}}});
    }
    // Changes the published addon or one of its versions
    void change(const QString &name, const QJsonValue &value, int version = 0)
    {
        if (version == 0) {
            m_entry[name] = value;
        } else {
            QJsonArray releases = m_entry[u"versions"_s].toArray();
            for (qsizetype index = 0; index < releases.size(); ++index) {
                QJsonObject release = releases[index].toObject();
                if (release[u"version"_s] == version) {
                    release[name] = value;
                    releases[index] = release;
                }
            }
            m_entry[u"versions"_s] = releases;
        }
        putIndex({{u"addons"_s, QJsonArray{m_entry}}});
    }
    QJsonObject entry() const { return m_entry; }

private:
    std::mutex m_mutex;
    QMap<QString, QByteArray> m_files;
    QStringList m_asked;
    QStringList m_posts;
    bool m_offline = false;
    bool m_githubBlocked = false;
    QJsonObject m_entry;
};

// A bar that isn't running
inline BarProcess stoppedBar()
{
    return {[] { return false; }, [] {}, [] { return true; }};
}

} // namespace testkit
