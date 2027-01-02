#pragma once

#include "addons/addon.h"
#include "addons/web.h"

#include <QHash>
#include <QMap>

#include <mutex>
#include <variant>

namespace addons {

inline constexpr char REPOSITORY_URL[] = "https://github.com/amnweb/yasb-addons";
// YASB's mirror of the addons repository. It also provides the install counts.
inline constexpr char MIRROR_URL[] = "https://api.yasb.dev/addons";

// The name of the repository, yasb-addons
QString repositoryName();
// The text shown for an addon or version that was disabled by the maintainers
QString disabledText();
// Reads the version from a manifest or from index.json
std::optional<int> versionIn(const QJsonObject &data);
// Reads the type from a manifest or from index.json. Returns nothing if this version of YASB doesn't know it.
std::optional<Type> typeIn(const QJsonObject &data);

// The addons repository on GitHub. If GitHub can't be reached or its rate limit is exceeded, YASB's mirror is used. All
// functions block while they wait for the server and throw background::Failure on errors. They can be called from any
// thread.
class Repository
{
public:
    explicit Repository(Web web);

    // All addons by their lowercase ID. Also throws if the maintainers disabled all addons. The result is cached until
    // forget() is called. Errors are cached as well, so the download isn't repeated for every addon.
    QMap<QString, QJsonObject> index();
    void forget();
    // The URL index.json was loaded from. The images of the addons are next to it.
    QString source();

    QByteArray file(const QString &path);
    QByteArray download(const QString &url) const { return m_web.download(url); }
    void post(const QString &url, const QByteArray &json) const { m_web.post(url, json); }

    // By the ID of the addon
    QHash<QString, Popularity> popularity() const;
    // Installs and updates per addon and day, and when they were counted
    QJsonObject statistics() const;
    // The path of the author's avatar
    QString avatar(const QString &author) const;

    // An addon's folder in the repository, such as widgets/amnweb/clock
    static QString folderOf(const QJsonObject &entry);
    // All versions that the maintainers haven't disabled. Empty if the addon itself is disabled.
    static QList<QJsonObject> enabledVersions(const QJsonObject &entry);
    // Returns the given version, or the newest one. Throws if it doesn't exist, or if the version or the addon is
    // disabled.
    static QJsonObject release(const QJsonObject &entry, std::optional<int> number = {});

private:
    using Index = QMap<QString, QJsonObject>;

    struct Source
    {
        QString url;
        QByteArray data;
    };
    Source findFile(const QString &path) const;
    Index readIndex();
    // Returns the content of url, which is cached in YASB's data folder. It is downloaded again when the file is older
    // than age. If the download fails or check throws, the cached file is used.
    QByteArray kept(const QString &url, const QString &file, std::chrono::seconds age,
                    const std::function<void(const QByteArray &)> &check) const;

    Web m_web;
    std::mutex m_mutex;
    std::variant<std::monostate, Index, background::Failure> m_index;
    QString m_source;
};

} // namespace addons
