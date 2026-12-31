#pragma once

#include "services/common/row_list.h"

struct TrayListIcon
{
    int id = 0;
    QString tip;
    QString source;

    bool operator==(const TrayListIcon &) const = default;
};

// A list of tray icons with the roles iconId, tip and source
class IconList : public RowList<TrayListIcon>
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    using Icon = TrayListIcon;

    explicit IconList(QObject *parent = nullptr);

    void update(const QList<Icon> &icons);

Q_SIGNALS:
    void countChanged();
};
