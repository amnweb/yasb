#pragma once

#include <QList>
#include <QObject>
#include <QString>

// An entry in the "All apps" list of the Start menu
struct StartApp
{
    // Family!App for a packaged app. For others, a different App User Model ID or a path. shell:AppsFolder\<id> starts
    // the app.
    QString id;
    QString name;
    // The program started by the shortcut of a desktop app. Empty for packaged apps.
    QString target;
    QString arguments;

    bool isPackaged() const { return id.contains(u'!'); }
    bool operator==(const StartApp &) const = default;
};

// A .lnk or .url file in the Start menu folder. The name is the name of the file.
struct StartShortcut
{
    QString name;
    QString path;

    bool operator==(const StartShortcut &) const = default;
};

struct ControlPanelItem
{
    QString name;
    QString clsid;
    // The name that opens it with control.exe /name
    QString canonicalName;
    QString description;

    bool operator==(const ControlPanelItem &) const = default;
};

struct StartContent
{
    // Sorted by name
    QList<StartApp> apps;
    QList<StartShortcut> shortcuts;
    QList<ControlPanelItem> controlPanel;

    bool operator==(const StartContent &) const = default;
};

// The content of the Start menu, shared by all widgets that show apps. It is loaded when it is needed for the first
// time, and again when apps change.
class StartApps : public QObject
{
    Q_OBJECT

public:
    static StartApps &instance();
    // Replaces the instance in tests
    static void setInstance(StartApps *apps);

    const StartContent &content() const { return m_content; }
    // Whether it has been loaded at least once
    bool isLoaded() const { return m_loaded; }

Q_SIGNALS:
    void changed();

protected:
    using QObject::QObject;
    void setContent(const StartContent &content);

private:
    StartContent m_content;
    bool m_loaded = false;
};

// This can take a moment and needs COM. Parts that can't be read are empty.
StartContent readStart();
