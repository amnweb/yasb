#pragma once

#include "cloud/models.h"
#include "services/common/row_list.h"

namespace cloud {

struct BackupRow
{
    Backup backup;
    // Contains a relative time such as "2 hours ago", so it is updated together with the row
    QString details;
    // True while the server is deleting the backup
    bool pending = false;

    bool operator==(const BackupRow &) const = default;
};

// The backups shown in the window, sorted from newest to oldest
class BackupList : public RowList<BackupRow>
{
public:
    explicit BackupList(QObject *parent);

    // Returns null if the backup isn't in the list
    const Backup *find(const QString &id) const;

    void show(const QList<Backup> &backups);
    void append(const QList<Backup> &backups);
    void prepend(const Backup &backup);
    // Replaces the backup that has the same ID
    void replace(const Backup &backup);
    void remove(const QString &id);
    void setPending(const QString &id, bool pending);
};

} // namespace cloud
