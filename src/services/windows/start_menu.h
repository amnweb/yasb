#pragma once

#include "win/shell/shortcut.h"

#include <QList>
#include <QStringList>

// The shortcuts in the Start menu of the current user and of all users. They are read when the object is created, which
// takes a moment, so don't do this on the GUI thread. Needs COM.
class StartMenu
{
public:
    struct Entry
    {
        QString path;
        // The name of the file without .lnk
        QString name;
        win::Shortcut shortcut;
    };

    StartMenu();

    // Finds the shortcut of the app with this ID, like the Windows taskbar does
    const Entry *withAppId(const QString &id) const;
    // Finds a shortcut that starts the program or has the same name. Shortcuts with a name from names are preferred, in
    // the order of the list.
    const Entry *ofProgram(const QString &program, const QStringList &names) const;
    // Finds a shortcut with one of these names. Case, dashes and underscores are ignored.
    const Entry *named(const QStringList &names) const;

private:
    QList<Entry> m_entries;
};
