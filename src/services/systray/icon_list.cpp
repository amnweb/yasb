#include "services/systray/icon_list.h"

IconList::IconList(QObject *parent)
    : RowList({{"iconId", &Icon::id}, {"tip", &Icon::tip}, {"source", &Icon::source}}, parent)
{
}

void IconList::update(const QList<Icon> &icons)
{
    if (replaceRows(icons))
        emit countChanged();
}
