#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QSet>
#include <QStringList>
#include <QtQmlIntegration/qqmlintegration.h>

// The apps and groups of the Launchpad in the order of the user. It is saved and shared by all bars. Every row is
// {group, appId, name, apps}. For an app, appId is set. For a group, name and the IDs of its apps are set. At first,
// the apps are sorted by name. New apps are added at the end, and uninstalled ones are removed. Hidden apps have no
// row.
class LaunchpadLayout : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("LaunchpadLayout is created by YASB")
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    // The installed apps that the user has hidden, in the order they were hidden
    Q_PROPERTY(QStringList hidden READ hidden NOTIFY hiddenChanged)

public:
    // An app or a group
    struct Item
    {
        QString app;
        // Only set for groups. They contain at least two apps.
        QString name;
        QStringList apps;

        bool isGroup() const { return !apps.isEmpty(); }
        bool operator==(const Item &) const = default;
    };

    // Shared by all bars, so that they don't overwrite each other's changes
    static LaunchpadLayout &instance();
    // Loads the saved layout. There are no rows until sync() is called with the installed apps.
    explicit LaunchpadLayout(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QHash<int, QByteArray> roleNames() const override;
    QVariant data(const QModelIndex &index, int role) const override;

    int count() const { return rowCount(); }
    QStringList hidden() const;
    const QList<Item> &items() const { return m_items; }

    // Updates the rows. Hidden apps stay hidden, even if they are temporarily uninstalled.
    void sync(const QStringList &installed);

    // All row parameters are indices before the change, and the number of rows stands for the end. All functions save
    // the layout, except move(), which is called continuously while dragging. commit() saves it afterwards. Functions
    // that return a row return -1 if nothing has changed.
    Q_INVOKABLE void move(int source, int before);
    Q_INVOKABLE void commit() { save(); }
    // Drops an app on another app, which creates a group there, or on a group. Returns the row of the group.
    Q_INVOKABLE int group(int source, int target);
    // Removes an app from a group and returns its new row
    Q_INVOKABLE int takeOut(int row, const QString &appId, int before);
    Q_INVOKABLE void hide(const QStringList &apps);
    // The apps are added at the end
    Q_INVOKABLE void unhide(const QStringList &apps);
    // Creates a group from any apps at the position of the first one, and returns its row
    Q_INVOKABLE int groupApps(const QStringList &apps);
    Q_INVOKABLE void ungroup(int row);
    Q_INVOKABLE void moveInGroup(int row, const QString &appId, int before);
    Q_INVOKABLE void renameGroup(int row, const QString &name);

    // Returns the row of an app, or -1 if it is in a group
    Q_INVOKABLE int rowOf(const QString &appId);
    // Returns an empty string for a group
    Q_INVOKABLE QString appAt(int row);
    Q_INVOKABLE bool isGroup(int row);
    // Returns an empty string for an app
    Q_INVOKABLE QString nameOf(int row);
    Q_INVOKABLE QStringList appsOf(int row);

Q_SIGNALS:
    void countChanged();
    void hiddenChanged();

private:
    void read();
    void save() const;
    Item *groupAt(int row);
    void rowChanged(int row);
    void insertRow(int row, const Item &item);
    void removeRow(int row);
    // Removes apps from rows and groups. Returns how many rows above before were removed.
    int take(const QStringList &apps, int before);

    QList<Item> m_items;
    QStringList m_hidden;
    QSet<QString> m_installed;
    bool m_synced = false;
};
