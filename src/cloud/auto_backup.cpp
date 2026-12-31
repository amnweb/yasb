#include "cloud/auto_backup.h"

#include "cloud/cloud_settings.h"
#include "cloud/operations.h"
#include "core/json_file.h"

#include <QCryptographicHash>

namespace {

// The size and modification time of each file, by name
QJsonObject stampsOf(const QList<cloud::ConfigFile> &files)
{
    QJsonObject stamps;
    for (const cloud::ConfigFile &file : files)
        stamps.insert(file.name, u"%1:%2"_s.arg(file.size).arg(file.changed));
    return stamps;
}

QString signatureOf(const QJsonObject &files)
{
    QCryptographicHash hash(QCryptographicHash::Sha256);
    for (auto file = files.begin(); file != files.end(); ++file)
        hash.addData(file.key().toUtf8() + '\0' + file.value().toString().toUtf8() + '\0');
    return QString::fromLatin1(hash.result().toHex());
}

struct State
{
    // Hashes of the files at the last check and at the last backup
    QString seen;
    QString backedUp;
    // The files at the last check. Only used to log what has changed.
    QJsonObject files;

    static QString file() { return cloud::dataPath(u"autobackup.json"_s); }

    static State load()
    {
        const QJsonObject data = readJson(file());
        return {data[u"last_seen"_s].toString(), data[u"last_backed_up"_s].toString(), data[u"files"_s].toObject()};
    }

    void save() const
    {
        writeJson(file(), QJsonObject{{u"last_seen"_s, seen}, {u"last_backed_up"_s, backedUp}, {u"files"_s, files}});
    }
};

QString differences(const QJsonObject &before, const QJsonObject &now)
{
    QStringList lines;
    for (auto file = now.begin(); file != now.end(); ++file) {
        if (!before.contains(file.key()))
            lines.append(u"added "_s + file.key());
        else if (before[file.key()] != file.value())
            lines.append(u"changed "_s + file.key());
    }
    for (const QString &name : before.keys()) {
        if (!now.contains(name))
            lines.append(u"removed "_s + name);
    }
    return lines.join(u", "_s);
}

void turnOff(cloud::Settings settings, const cloud::Outside &outside)
{
    // Save the setting first, because the window shows it. If removing the task fails, the task removes itself on its
    // next run.
    settings.autoBackup = false;
    if (!settings.save())
        return;
    try {
        outside.setSchedule(false);
    } catch (const background::Failure &failure) {
        qWarning().noquote() << "Could not remove the scheduled task -" << failure.text;
    }
    outside.showToast({.title = u"Automatic backup turned off"_s,
                       .message = u"Your subscription is not active, so YASB Cloud has stopped backing up "
                                  "automatically."_s,
                       .button = u"Manage subscription"_s,
                       .link = QUrl(QLatin1StringView(settings::CLOUD_URL) + u"/account"_s)});
}

void check(const cloud::Outside &outside)
{
    using namespace cloud;
    const Settings settings = Settings::load();
    if (!settings.autoBackup) {
        outside.setSchedule(false);
        return;
    }
    State state = State::load();
    const QJsonObject files = stampsOf(configFiles(settings.exclude));
    const QString signature = signatureOf(files);
    if (signature != state.seen) {
        qDebug().noquote() << "Waiting for the config to stay the same -" << differences(state.files, files);
        state.seen = signature;
        state.files = files;
        state.save();
        return;
    }
    if (signature == state.backedUp) {
        qDebug() << "Nothing changed";
        return;
    }

    Session session(outside.server);
    // Keep the task, so that the backups continue when the user signs in again
    if (!session.load()) {
        qDebug() << "Nobody is signed in";
        return;
    }
    Api api(session);
    const Account account = api.account();
    if (!account.canWrite) {
        qDebug() << "Without a subscription, automatic backup turns off";
        turnOff(settings, outside);
        return;
    }
    backUp(api, deviceName() + u" (auto)"_s, account.mostPerBackup, [](const QString &) {});
    qDebug() << "Backed up";
}

} // namespace

int cloud::autoBackup(const Outside &outside)
{
    try {
        check(outside);
        return 0;
    } catch (...) {
        // Not critical, because the next check tries again
        qWarning().noquote() << "The automatic backup failed -" << background::caught(u"Unknown error"_s);
        return 1;
    }
}

void cloud::rememberBackedUp(const QList<ConfigFile> &files)
{
    const QJsonObject stamps = stampsOf(files);
    const QString signature = signatureOf(stamps);
    State{signature, signature, stamps}.save();
}
