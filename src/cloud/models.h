#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>

// Data from the server about an account and its backups
namespace cloud {

// The server sends this value if a plan has no limit
inline constexpr qint64 UNLIMITED = -1;

struct Account
{
    QString email;

    // Empty without a subscription
    QString plan;
    QString status;
    QString periodEnd;
    bool cancelled = false;

    bool canRead = false;
    bool canWrite = false;
    // Why backups are not possible, or what the problem is
    QString reason;
    // When the backups will be deleted
    QString readUntil;

    qint64 mostStorage = 0;
    qint64 mostPerBackup = 0;
    qint64 mostBackups = 0;
    qint64 storage = 0;
    qint64 backups = 0;

    static Account fromJson(const QJsonObject &data);

    // normal, caution or critical
    QString state() const;
    QString planText() const;
    // The problem the user has to fix, or an empty string
    QString problem() const;
    QString usageText() const;
    // From 0 to 1, or -1 if there is no limit
    double storageUsed() const;

private:
    QString restriction() const;
    bool isNearlyFull() const;
    QString storageText() const;
};

struct Backup
{
    QString id;
    QString note;
    QString device;
    QString version;
    QString created;
    qint64 size = 0;
    // Empty if the backup isn't shared
    QString shareUrl;

    static Backup fromJson(const QJsonObject &data);
    bool operator==(const Backup &) const = default;

    // For example "2 hours ago  ·  1.2 MB  ·  DESKTOP  ·  v3.0.0"
    QString details() const;
    // The name of the folder for a saved copy
    QString folderName() const;
};

struct BackupPage
{
    QList<Backup> backups;
    // The total number on all pages
    int total = 0;
};

QString sizeText(qint64 bytes);

} // namespace cloud
