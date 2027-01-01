#pragma once

#include "services/taskbar/jump_list.h"
#include "services/taskbar/taskbar_pins.h"
#include "services/windows/window_tracker.h"

#include <QObject>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

// The pinned apps and open windows for a taskbar widget. All widgets share the pinned apps, but every widget has its
// own settings for the windows it shows.
class TaskbarApps : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // Only show windows on this screen. If it is empty, all windows are shown.
    Q_PROPERTY(QString screenName READ screenName WRITE setScreenName NOTIFY settingsChanged)
    // Without cloaked windows, such as those on other virtual desktops
    Q_PROPERTY(bool onlyVisible READ onlyVisible WRITE setOnlyVisible NOTIFY settingsChanged)
    // Without windows that can't be minimized, such as some dialogs
    Q_PROPERTY(bool strictFiltering READ strictFiltering WRITE setStrictFiltering NOTIFY settingsChanged)
    // Windows to leave out, by their exact class, process or title
    Q_PROPERTY(QStringList ignoreClasses READ ignoreClasses WRITE setIgnoreClasses NOTIFY settingsChanged)
    Q_PROPERTY(QStringList ignoreProcesses READ ignoreProcesses WRITE setIgnoreProcesses NOTIFY settingsChanged)
    Q_PROPERTY(QStringList ignoreTitles READ ignoreTitles WRITE setIgnoreTitles NOTIFY settingsChanged)
    // The pinned apps in their order, followed by all others in the order they were opened: {id, name, pinned, icon,
    // windows}. name is empty if the app isn't pinned. windows contains the open windows on this taskbar: {hwnd, appId,
    // title, icon, process, className, active, flashing, minimized, cloaked, canMinimize}.
    Q_PROPERTY(QVariantList apps READ apps NOTIFY appsChanged)
    // Increases when icons have finished loading. It is added to the icon URLs, so that QML requests them again.
    Q_PROPERTY(int iconRevision READ iconRevision NOTIFY appsChanged)
    // Whether this version of Windows supports Peek, which only shows one window on the desktop
    Q_PROPERTY(bool peekAvailable READ peekAvailable CONSTANT)

public:
    using ReadJumpList = std::function<JumpList(const QString &, const std::optional<OpenWindow> &, int)>;

    explicit TaskbarApps(QObject *parent = nullptr);
    explicit TaskbarApps(const ReadJumpList &read, QObject *parent = nullptr);

    QString screenName() const { return m_screenName; }
    void setScreenName(const QString &name) { set(m_screenName, name); }
    bool onlyVisible() const { return m_onlyVisible; }
    void setOnlyVisible(bool only) { set(m_onlyVisible, only); }
    bool strictFiltering() const { return m_strictFiltering; }
    void setStrictFiltering(bool strict) { set(m_strictFiltering, strict); }
    QStringList ignoreClasses() const { return m_ignoreClasses; }
    void setIgnoreClasses(const QStringList &names) { set(m_ignoreClasses, names); }
    QStringList ignoreProcesses() const { return m_ignoreProcesses; }
    void setIgnoreProcesses(const QStringList &names) { set(m_ignoreProcesses, names); }
    QStringList ignoreTitles() const { return m_ignoreTitles; }
    void setIgnoreTitles(const QStringList &titles) { set(m_ignoreTitles, titles); }

    QVariantList apps() const { return m_apps; }
    int iconRevision() const;
    bool peekAvailable() const;

    // Activates a window, or minimizes it if it is already active
    Q_INVOKABLE void activate(int hwnd);
    // Activates a window, for example when a file is dragged over its button
    Q_INVOKABLE void focus(int hwnd);
    // Closes a window in the same way as its close button
    Q_INVOKABLE void close(int hwnd);
    // Starts an app. arguments are added to the ones of the app itself.
    Q_INVOKABLE void launch(const QString &appId) { launch(appId, {}); }
    Q_INVOKABLE void launch(const QString &appId, const QString &arguments);
    // Pins an open app at this position in the list of pinned apps, or at the end for -1
    Q_INVOKABLE void pin(const QString &appId) { pin(appId, -1); }
    Q_INVOKABLE void pin(const QString &appId, int index);
    Q_INVOKABLE void unpin(const QString &appId);
    // Returns the last known jump list of an app as {name, items} and starts reading it again in the background. The
    // items are described in services/taskbar/jump_list.h.
    Q_INVOKABLE QVariantMap jumpList(const QString &appId);
    // Reads the jump list in the background and emits jumpListRead. If that takes too long, the signal contains the
    // last known list.
    Q_INVOKABLE void readJumpList(const QString &appId);
    // Shows only the given window and these windows of YASB on the desktop. The first one has to be the preview. A hwnd
    // of 0 ends Peek.
    Q_INVOKABLE void peek(int hwnd, const QVariantList &keep);
    // Windows asks the user for confirmation
    Q_INVOKABLE void emptyRecycleBin();
    // Moves a pinned app to this position in the list of pinned apps
    Q_INVOKABLE void move(const QString &appId, int index);

Q_SIGNALS:
    void settingsChanged();
    void appsChanged();
    void jumpListRead(const QString &appId, const QVariantMap &jumpList);

private:
    template<typename T>
    void set(T &setting, const T &value)
    {
        if (setting == value)
            return;
        setting = value;
        emit settingsChanged();
        publish();
    }
    bool shows(const OpenWindow &window, HMONITOR monitor) const;
    void publish();
    void startReading(const QString &appId);
    QVariantMap knownJumpList(const QString &appId) const;

    const ReadJumpList m_read;
    // The last known jump lists, by app ID
    QHash<QString, JumpList> m_jumpLists;
    QSet<QString> m_reading;
    // Apps for which jumpListRead still has to be emitted
    QSet<QString> m_awaited;
    // Apps that are being looked up to open them
    QSet<QString> m_opening;
    WindowTracker *m_tracker;
    TaskbarPins *m_pins;
    QVariantList m_apps;
    QString m_screenName;
    bool m_onlyVisible = false;
    bool m_strictFiltering = true;
    QStringList m_ignoreClasses;
    QStringList m_ignoreProcesses;
    QStringList m_ignoreTitles;
};
