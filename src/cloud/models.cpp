#include "cloud/models.h"

#include <QDateTime>
#include <QLocale>
#include <QRegularExpression>

using namespace std::chrono_literals;

namespace {

// As a fraction of the storage limit
constexpr double NEARLY_FULL = 0.8;

const QString SEPARATOR = u" · "_s;

QDateTime timeIn(const QString &text)
{
    return QDateTime::fromString(text, Qt::ISODate);
}

QString dateText(const QDateTime &time, const QString &format)
{
    return QLocale::c().toString(time.toLocalTime(), format);
}

QString joined(QStringList parts)
{
    parts.removeAll(QString());
    return parts.join(SEPARATOR);
}

QString counted(qint64 count, const QString &unit)
{
    return u"%1 %2%3"_s.arg(count).arg(unit, count == 1 ? QString() : u"s"_s);
}

QString agoText(const QString &created)
{
    const QDateTime time = timeIn(created);
    if (!time.isValid())
        return created;
    const qint64 seconds = time.secsTo(QDateTime::currentDateTimeUtc()), days = seconds / 86400;
    if (seconds < 90)
        return u"Just now"_s;
    if (seconds < 3600)
        return u"%1 min ago"_s.arg(seconds / 60);
    if (days == 0)
        return counted(seconds / 3600, u"hour"_s) + u" ago"_s;
    if (days < 30)
        return counted(days, u"day"_s) + u" ago"_s;
    return dateText(time, u"dd MMM yyyy, HH:mm"_s);
}

} // namespace

QString cloud::sizeText(qint64 bytes)
{
    if (bytes < 1024)
        return u"%1 B"_s.arg(bytes);
    double size = double(bytes) / 1024;
    QString unit = u"KB"_s;
    for (const QString &larger : {u"MB"_s, u"GB"_s}) {
        if (size < 1024)
            break;
        size /= 1024;
        unit = larger;
    }
    return u"%1 %2"_s.arg(size, 0, 'f', 1).arg(unit);
}

cloud::Account cloud::Account::fromJson(const QJsonObject &data)
{
    const QJsonObject user = data[u"user"_s].toObject(), subscription = data[u"subscription"_s].toObject();
    const QJsonObject access = data[u"access"_s].toObject(), limits = data[u"limits"_s].toObject();
    const QJsonObject usage = data[u"usage"_s].toObject();
    return {.email = user[u"email"_s].toString(),
            .plan = subscription[u"plan_id"_s].toString(),
            .status = subscription[u"status"_s].toString(),
            .periodEnd = subscription[u"current_period_end"_s].toString(),
            .cancelled = subscription[u"cancel_at_period_end"_s].toBool(),
            .canRead = access[u"can_read"_s].toBool(),
            .canWrite = access[u"can_write"_s].toBool(),
            .reason = access[u"reason"_s].toString(),
            .readUntil = access[u"read_until"_s].toString(),
            .mostStorage = limits[u"max_storage_bytes"_s].toInteger(),
            .mostPerBackup = limits[u"max_snapshot_bytes"_s].toInteger(),
            .mostBackups = limits[u"max_snapshots"_s].toInteger(),
            .storage = usage[u"bytes"_s].toInteger(),
            .backups = usage[u"snapshots"_s].toInteger()};
}

QString cloud::Account::state() const
{
    if (!canWrite)
        return u"critical"_s;
    const bool isActive = status.isEmpty() || status == "active"_L1 || status == "trialing"_L1;
    return isNearlyFull() || !isActive ? u"caution"_s : u"normal"_s;
}

// Tells which functions are restricted, but not why. The server returns payment_past_due in several cases: while
// backups still work, when only backups are blocked and when everything is blocked.
QString cloud::Account::restriction() const
{
    if (reason == "no_subscription"_L1)
        return u"No active subscription"_s;
    if (!canRead)
        return u"Subscription expired"_s;
    if (!canWrite)
        return u"Subscription ended"_s;
    return reason == "payment_past_due"_L1 ? u"Payment failed"_s : QString();
}

QString cloud::Account::planText() const
{
    if (const QString text = restriction(); !text.isEmpty())
        return text;
    if (plan.isEmpty())
        return u"No subscription"_s;
    const QDateTime end = timeIn(periodEnd);
    const bool ends = cancelled || status == "cancelled"_L1;
    return joined(
        {plan.first(1).toUpper() + plan.sliced(1),
         end.isValid() ? (ends ? u"Ends "_s : u"Active until "_s) + dateText(end, u"dd MMM yyyy"_s) : QString()});
}

QString cloud::Account::problem() const
{
    if (const QString text = restriction(); !text.isEmpty()) {
        const QDateTime end = timeIn(readUntil);
        const bool areDeleted = !canWrite && canRead && end.isValid();
        return joined({text, areDeleted ? u"Backups deleted "_s + dateText(end, u"dd MMM"_s) : QString()});
    }
    return isNearlyFull() ? joined({u"Storage almost full"_s, storageText()}) : QString();
}

QString cloud::Account::usageText() const
{
    return joined({storageText(), mostBackups > 0 ? u"%1 of %2 backups"_s.arg(backups).arg(mostBackups)
                                                  : counted(backups, u"backup"_s)});
}

double cloud::Account::storageUsed() const
{
    return mostStorage > 0 ? qMin(1.0, double(storage) / double(mostStorage)) : -1;
}

bool cloud::Account::isNearlyFull() const
{
    return storageUsed() >= NEARLY_FULL;
}

QString cloud::Account::storageText() const
{
    return mostStorage > 0 ? u"%1 of %2"_s.arg(sizeText(storage), sizeText(mostStorage)) : QString();
}

cloud::Backup cloud::Backup::fromJson(const QJsonObject &data)
{
    return {.id = data[u"id"_s].toString(),
            .note = data[u"note"_s].toString(),
            .device = data[u"device_name"_s].toString(),
            .version = data[u"app_version"_s].toString(),
            .created = data[u"created_at"_s].toString(),
            .size = data[u"size_bytes"_s].toInteger(),
            .shareUrl = data[u"share"_s][u"url"_s].toString()};
}

QString cloud::Backup::details() const
{
    const QString pc = device.isEmpty() ? u"Unknown PC"_s : device;
    return u"%1  ·  %2  ·  %3  ·  v%4"_s.arg(agoText(created), sizeText(size), pc,
                                             version.isEmpty() ? u"Unknown"_s : version);
}

QString cloud::Backup::folderName() const
{
    // The text comes from the server and is used in a path, so remove invalid characters
    static const QRegularExpression notAllowed(u"[^0-9-]"_s);
    return u"yasb-backup-"_s + created.first(qMin<qsizetype>(19, created.size())).replace(notAllowed, u"-"_s);
}
