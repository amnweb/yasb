#include "cloud/backup_list.h"

namespace {

cloud::BackupRow rowOf(const cloud::Backup &backup)
{
    return {backup, backup.details()};
}

} // namespace

cloud::BackupList::BackupList(QObject *parent)
    : RowList({{"snapshotId", [](const BackupRow &row) { return row.backup.id; }},
               {"note", [](const BackupRow &row) { return row.backup.note.trimmed(); }},
               {"details", &BackupRow::details},
               {"shareUrl", [](const BackupRow &row) { return row.backup.shareUrl; }},
               {"pending", &BackupRow::pending}},
              parent)
{
}

const cloud::Backup *cloud::BackupList::find(const QString &id) const
{
    const auto row = std::ranges::find(rows(), id, [](const BackupRow &r) { return r.backup.id; });
    return row == rows().end() ? nullptr : &row->backup;
}

void cloud::BackupList::show(const QList<Backup> &backups)
{
    QList<BackupRow> all;
    for (const Backup &backup : backups)
        all.append(rowOf(backup));
    replaceRows(all);
}

void cloud::BackupList::append(const QList<Backup> &backups)
{
    QList<BackupRow> all = rows();
    for (const Backup &backup : backups) {
        // If another PC adds a backup, a backup that is already loaded can appear again on the next page
        if (find(backup.id) == nullptr)
            all.append(rowOf(backup));
    }
    replaceRows(all);
}

void cloud::BackupList::prepend(const Backup &backup)
{
    replaceRows(QList{rowOf(backup)} + rows());
}

void cloud::BackupList::replace(const Backup &backup)
{
    QList<BackupRow> all = rows();
    for (BackupRow &row : all) {
        if (row.backup.id == backup.id)
            row = rowOf(backup);
    }
    replaceRows(all);
}

void cloud::BackupList::remove(const QString &id)
{
    QList<BackupRow> all = rows();
    all.removeIf([&](const BackupRow &row) { return row.backup.id == id; });
    replaceRows(all);
}

void cloud::BackupList::setPending(const QString &id, bool pending)
{
    QList<BackupRow> all = rows();
    for (BackupRow &row : all) {
        if (row.backup.id == id)
            row.pending = pending;
    }
    replaceRows(all);
}
