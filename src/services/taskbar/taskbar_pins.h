#pragma once

#include "icons/icon_source.h"
#include "services/windows/open_window.h"

#include <QHash>
#include <QObject>
#include <QStringList>

// The apps pinned to the taskbars of YASB. They are saved in pins.json.
class TaskbarPins : public QObject
{
    Q_OBJECT

public:
    struct Pin
    {
        QString title;
        // The shortcut that starts the app, if it needs one
        QString shortcut;

        bool operator==(const Pin &) const = default;
    };
    // The program and arguments that start an app
    struct Command
    {
        QString target;
        QString arguments;
        QString directory;

        bool operator==(const Command &) const = default;

        // Finds out how to open an app. arguments are added after the app's own. pin is empty if the app isn't pinned,
        // and the target is empty if the app can't be opened. Must not run on the GUI thread, because an offline
        // network drive can block it for a long time. COM has to be initialized.
        static Command of(const QString &id, const Pin &pin, const QString &arguments);
    };

    // Returns the instance shared by all widgets
    static TaskbarPins *instance();
    // The first object is used as the shared instance, so that tests can create their own
    explicit TaskbarPins(QObject *parent = nullptr);
    ~TaskbarPins() override;

    // The IDs of the apps in their order, see services/windows/app_id.h
    const QStringList &ids() const { return m_ids; }
    bool contains(const QString &id) const { return m_pins.contains(id); }
    Pin pin(const QString &id) const { return m_pins.value(id); }
    // The icon of a pinned app. Right after pinning this is a guess, and changed() is emitted once the icon file has
    // been found. The icon of the Recycle Bin shows whether it is full.
    IconSource icon(const QString &id) const;

    // Adds the app at this position in the list of pinned apps, or at the end for -1. Its shortcut is searched in the
    // background and added later.
    void add(const OpenWindow &window, int index);
    void remove(const QString &id);
    void move(const QString &id, int index);

Q_SIGNALS:
    void changed();

private:
    void save();
    void findIcons(const QStringList &ids);
    void watchRecycleBin();

    QHash<QString, Pin> m_pins;
    QStringList m_ids;
    // The icons that have already been looked up, by app ID
    QHash<QString, IconSource> m_icons;
    // The Recycle Bin is watched as long as this object exists
    std::unique_ptr<QObject> m_binUser;
};
