#pragma once

#include "services/apps/start_apps.h"
#include "services/launchpad/launchpad_layout.h"

#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <optional>

class QWindow;

// The apps from the Start menu in the order of the user and with their groups. Documents, web links, consoles and
// uninstallers are left out.
class LaunchpadApps : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // Sorted by name: {id, name, kind, target, arguments, icon}. kind is store or desktop. target and arguments are the
    // command of a desktop app. icon is a URL, and QML replaces its last part with iconRevision.
    Q_PROPERTY(QVariantList apps READ apps NOTIFY appsChanged)
    Q_PROPERTY(LaunchpadLayout *layout READ layout CONSTANT)
    // True until the Start menu has been loaded for the first time
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    // Increases when icons have finished loading
    Q_PROPERTY(int iconRevision READ iconRevision NOTIFY iconsChanged)

public:
    struct Command
    {
        QString target;
        QString parameters;
        bool asAdmin = false;

        bool operator==(const Command &) const = default;
    };

    explicit LaunchpadApps(QObject *parent = nullptr);

    QVariantList apps() const { return m_apps; }
    LaunchpadLayout *layout() const { return &LaunchpadLayout::instance(); }
    bool loading() const { return m_loading; }
    int iconRevision() const;

    // Starts the app like the Start menu
    Q_INVOKABLE void launch(const QString &appId);
    // For desktop apps that start a program: run_as_admin, open_file_location and uninstall. For all others, only
    // uninstall.
    Q_INVOKABLE QStringList actions(const QString &appId);
    Q_INVOKABLE void run(const QString &appId, const QString &action);
    // Activates a window of YASB. This is needed for a popup that was opened with a hotkey.
    Q_INVOKABLE void takeFocus(QWindow *window);

    // The command for run(), or nothing if the app doesn't support this action
    std::optional<Command> commandOf(const QString &appId, const QString &action);
    // Whether the entry of the Start menu is an app
    static bool isApp(const StartApp &entry);

Q_SIGNALS:
    void appsChanged();
    void loadingChanged();
    void iconsChanged();

private:
    void update();

    QVariantList m_apps;
    // The key is the ID of the app
    QHash<QString, StartApp> m_desktopApps;
    bool m_loading = true;
};
