#include "services/launchpad/launchpad_layout.h"

#include "core/json_file.h"
#include "core/paths.h"

#include <QCoreApplication>

namespace {

enum Role { Group = Qt::UserRole, AppId, Name, Apps };

QString newGroup()
{
    return u"New group"_s;
}

QString layoutFile()
{
    return paths::appData(u"services/launchpad/layout.json"_s);
}

LaunchpadLayout::Item groupOf(const QString &name, const QStringList &apps)
{
    return {{}, name, apps};
}

// A group with only one app is replaced by the app
LaunchpadLayout::Item itemOf(const QString &name, const QStringList &apps)
{
    return apps.size() == 1 ? LaunchpadLayout::Item{apps.first(), {}, {}} : groupOf(name, apps);
}

QStringList textsIn(const QJsonValue &value)
{
    QStringList texts;
    for (const QJsonValue &entry : value.toArray()) {
        if (entry.isString())
            texts.append(entry.toString());
    }
    return texts;
}

} // namespace

LaunchpadLayout &LaunchpadLayout::instance()
{
    static auto *layout = new LaunchpadLayout(QCoreApplication::instance());
    return *layout;
}

LaunchpadLayout::LaunchpadLayout(QObject *parent)
    : QAbstractListModel(parent)
{
    read();
}

int LaunchpadLayout::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() || !m_synced ? 0 : int(m_items.size());
}

QHash<int, QByteArray> LaunchpadLayout::roleNames() const
{
    return {{Group, "group"}, {AppId, "appId"}, {Name, "name"}, {Apps, "apps"}};
}

QVariant LaunchpadLayout::data(const QModelIndex &index, int role) const
{
    if (index.row() < 0 || index.row() >= rowCount())
        return {};
    const Item &item = m_items[index.row()];
    switch (role) {
    case Group:
        return item.isGroup();
    case AppId:
        return item.app;
    case Name:
        return item.name;
    case Apps:
        return item.apps;
    default:
        return {};
    }
}

QStringList LaunchpadLayout::hidden() const
{
    QStringList hidden = m_hidden;
    hidden.removeIf([this](const QString &app) { return !m_installed.contains(app); });
    return hidden;
}

void LaunchpadLayout::sync(const QStringList &installed)
{
    const QStringList hiddenBefore = hidden();
    m_installed = QSet(installed.cbegin(), installed.cend());
    if (hidden() != hiddenBefore)
        emit hiddenChanged();

    QSet<QString> left = m_installed;
    left.subtract(QSet(m_hidden.cbegin(), m_hidden.cend()));
    QList<Item> items;
    for (const Item &item : std::as_const(m_items)) {
        QStringList apps = item.isGroup() ? item.apps : QStringList{item.app};
        // Every app can only be in the layout once
        apps.removeIf([&left](const QString &app) { return !left.remove(app); });
        if (!apps.isEmpty())
            items.append(itemOf(item.name, apps));
    }
    for (const QString &app : installed) {
        if (left.remove(app))
            items.append({app, {}, {}});
    }
    if (m_synced && items == m_items)
        return;
    beginResetModel();
    m_items = items;
    m_synced = true;
    endResetModel();
    emit countChanged();
    save();
}

void LaunchpadLayout::move(int source, int before)
{
    if (source < 0 || source >= m_items.size() || before < 0 || before > m_items.size() || before == source
        || before == source + 1)
        return;
    beginMoveRows({}, source, source, {}, before);
    m_items.move(source, before > source ? before - 1 : before);
    endMoveRows();
}

int LaunchpadLayout::group(int source, int target)
{
    const QString app = appAt(source);
    if (source == target || app.isEmpty() || target < 0 || target >= m_items.size())
        return -1;
    Item &onto = m_items[target];
    if (onto.isGroup())
        onto.apps.append(app);
    else
        onto = groupOf(newGroup(), {onto.app, app});
    rowChanged(target);
    removeRow(source);
    emit countChanged();
    save();
    return source < target ? target - 1 : target;
}

int LaunchpadLayout::takeOut(int row, const QString &appId, int before)
{
    Item *group = groupAt(row);
    if (group == nullptr || !group->apps.removeOne(appId))
        return -1;
    *group = itemOf(group->name, group->apps);
    rowChanged(row);
    before = std::clamp(before, 0, int(m_items.size()));
    insertRow(before, {appId, {}, {}});
    emit countChanged();
    save();
    return before;
}

void LaunchpadLayout::hide(const QStringList &apps)
{
    QStringList hiding = apps;
    hiding.removeDuplicates();
    hiding.removeIf([this](const QString &app) { return m_hidden.contains(app); });
    if (hiding.isEmpty())
        return;
    take(hiding, 0);
    m_hidden += hiding;
    emit countChanged();
    emit hiddenChanged();
    save();
}

void LaunchpadLayout::unhide(const QStringList &apps)
{
    QStringList showing = m_hidden;
    showing.removeIf([&apps](const QString &app) { return !apps.contains(app); });
    if (showing.isEmpty())
        return;
    m_hidden.removeIf([&showing](const QString &app) { return showing.contains(app); });
    showing.removeIf([this](const QString &app) { return !m_installed.contains(app); });
    for (const QString &app : std::as_const(showing))
        insertRow(int(m_items.size()), {app, {}, {}});
    if (!showing.isEmpty())
        emit countChanged();
    emit hiddenChanged();
    save();
}

int LaunchpadLayout::groupApps(const QStringList &apps)
{
    // Keeps the current order
    QStringList found;
    int first = -1;
    for (int row = 0; row < m_items.size(); ++row) {
        const Item &item = m_items[row];
        for (const QString &app : item.isGroup() ? item.apps : QStringList{item.app}) {
            if (!apps.contains(app))
                continue;
            found.append(app);
            if (first < 0)
                first = row;
        }
    }
    if (found.size() < 2)
        return -1;
    const int row = first - take(found, first);
    insertRow(row, groupOf(newGroup(), found));
    emit countChanged();
    save();
    return row;
}

void LaunchpadLayout::ungroup(int row)
{
    const QStringList apps = appsOf(row);
    if (apps.isEmpty())
        return;
    removeRow(row);
    for (qsizetype index = 0; index < apps.size(); ++index)
        insertRow(row + int(index), {apps[index], {}, {}});
    emit countChanged();
    save();
}

void LaunchpadLayout::moveInGroup(int row, const QString &appId, int before)
{
    Item *group = groupAt(row);
    const int source = group != nullptr ? int(group->apps.indexOf(appId)) : -1;
    if (source < 0 || before < 0 || before > group->apps.size() || before == source || before == source + 1)
        return;
    group->apps.move(source, before > source ? before - 1 : before);
    rowChanged(row);
    save();
}

void LaunchpadLayout::renameGroup(int row, const QString &name)
{
    Item *group = groupAt(row);
    const QString wanted = name.trimmed().isEmpty() ? newGroup() : name.trimmed();
    if (group == nullptr || group->name == wanted)
        return;
    group->name = wanted;
    rowChanged(row);
    save();
}

int LaunchpadLayout::rowOf(const QString &appId)
{
    const auto found = std::ranges::find(m_items, appId, &Item::app);
    return appId.isEmpty() || found == m_items.end() ? -1 : int(found - m_items.begin());
}

QString LaunchpadLayout::appAt(int row)
{
    return m_items.value(row).app;
}

bool LaunchpadLayout::isGroup(int row)
{
    return m_items.value(row).isGroup();
}

QString LaunchpadLayout::nameOf(int row)
{
    return m_items.value(row).name;
}

QStringList LaunchpadLayout::appsOf(int row)
{
    return m_items.value(row).apps;
}

void LaunchpadLayout::read()
{
    const QJsonObject saved = readJson(layoutFile());
    for (const QJsonValue &entry : saved[u"order"].toArray()) {
        if (entry.isString()) {
            m_items.append({entry.toString(), {}, {}});
        } else if (const QStringList apps = textsIn(entry[u"apps"]); !apps.isEmpty()) {
            const QString name = entry[u"name"].toString();
            m_items.append(groupOf(name.isEmpty() ? newGroup() : name, apps));
        }
    }
    m_hidden = textsIn(saved[u"hidden"]);
}

void LaunchpadLayout::save() const
{
    QJsonArray order;
    for (const Item &item : m_items) {
        if (item.isGroup())
            order.append(QJsonObject{{u"name"_s, item.name}, {u"apps"_s, QJsonArray::fromStringList(item.apps)}});
        else
            order.append(item.app);
    }
    writeJson(layoutFile(), QJsonObject{{u"order"_s, order}, {u"hidden"_s, QJsonArray::fromStringList(m_hidden)}});
}

LaunchpadLayout::Item *LaunchpadLayout::groupAt(int row)
{
    return isGroup(row) ? &m_items[row] : nullptr;
}

void LaunchpadLayout::rowChanged(int row)
{
    emit dataChanged(index(row), index(row));
}

void LaunchpadLayout::insertRow(int row, const Item &item)
{
    beginInsertRows({}, row, row);
    m_items.insert(row, item);
    endInsertRows();
}

void LaunchpadLayout::removeRow(int row)
{
    beginRemoveRows({}, row, row);
    m_items.removeAt(row);
    endRemoveRows();
}

int LaunchpadLayout::take(const QStringList &apps, int before)
{
    int gone = 0;
    for (int row = int(m_items.size()) - 1; row >= 0; --row) {
        const Item &item = m_items[row];
        QStringList kept = item.isGroup() ? item.apps : QStringList{item.app};
        if (kept.removeIf([&apps](const QString &app) { return apps.contains(app); }) == 0)
            continue;
        if (!kept.isEmpty()) {
            m_items[row] = itemOf(item.name, kept);
            rowChanged(row);
        } else {
            removeRow(row);
            gone += row < before;
        }
    }
    return gone;
}
