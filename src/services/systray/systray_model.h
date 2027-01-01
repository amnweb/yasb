#pragma once

#include "services/systray/icon_list.h"
#include "services/systray/tray_icons.h"
#include "services/systray/tray_menu.h"

#include <QMap>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

// The tray icons for a bar: pinned icons on the bar and all others in the popup, in the order set by the user. The
// order is saved for each screen in services/systray.
class SystrayModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // The screen of the bar. The order is saved for this screen.
    Q_PROPERTY(QString screenName READ screenName WRITE setScreenName NOTIFY settingsChanged)
    // The icons of Windows
    Q_PROPERTY(bool showBattery READ showBattery WRITE setShowBattery NOTIFY settingsChanged)
    Q_PROPERTY(bool showVolume READ showVolume WRITE setShowVolume NOTIFY settingsChanged)
    Q_PROPERTY(bool showNetwork READ showNetwork WRITE setShowNetwork NOTIFY settingsChanged)
    // Names of programs without .exe whose icons are hidden
    Q_PROPERTY(QStringList hideIcons READ hideIcons WRITE setHideIcons NOTIFY settingsChanged)
    // Whether to use the hook in Explorer or a window that acts as the taskbar. The value of the first widget is used
    // for all.
    Q_PROPERTY(bool useHook READ useHook WRITE setUseHook NOTIFY settingsChanged)
    Q_PROPERTY(RowModel *pinnedIcons READ pinnedIcons CONSTANT)
    Q_PROPERTY(RowModel *unpinnedIcons READ unpinnedIcons CONSTANT)
    // Whether the menu of an icon from the popup is open. The popup has to stay open during that time.
    Q_PROPERTY(bool menuOpen READ menuOpen NOTIFY menuOpenChanged)

public:
    explicit SystrayModel(QObject *parent = nullptr);

    QString screenName() const { return m_screenName; }
    void setScreenName(const QString &name);
    bool showBattery() const { return m_showBattery; }
    void setShowBattery(bool show) { set(m_showBattery, show); }
    bool showVolume() const { return m_showVolume; }
    void setShowVolume(bool show) { set(m_showVolume, show); }
    bool showNetwork() const { return m_showNetwork; }
    void setShowNetwork(bool show) { set(m_showNetwork, show); }
    QStringList hideIcons() const { return m_hideIcons; }
    void setHideIcons(const QStringList &names) { set(m_hideIcons, names); }
    bool useHook() const { return m_useHook; }
    void setUseHook(bool use) { set(m_useHook, use); }
    IconList *pinnedIcons() { return &m_pinnedIcons; }
    IconList *unpinnedIcons() { return &m_unpinnedIcons; }
    bool menuOpen() const { return m_menu.isOpen(); }

    // button is a Qt::MouseButton
    Q_INVOKABLE void click(int iconId, int button);
    Q_INVOKABLE void doubleClick(int iconId);
    Q_INVOKABLE void togglePinned(int iconId);
    // Moves an icon before the one at index, or to the end if index is -1. index also counts the moved icon.
    Q_INVOKABLE void moveIcon(int iconId, bool pinned, int index);
    // Asks all apps to add their icons again
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void settingsChanged();
    void menuOpenChanged();

private:
    struct State
    {
        bool pinned = false;
        int index = 0;
    };

    template<typename T>
    void set(T &setting, const T &value)
    {
        if (setting == value)
            return;
        setting = value;
        emit settingsChanged();
        publish();
    }
    void start();
    void place(const TrayIcon &icon);
    int savedIndex(const TrayIcon &icon) const;
    bool shows(const TrayIcon &icon) const;
    // Returns only the visible icons
    QList<TrayIcon> shown(const QList<int> &ids) const;
    void publish();
    void expectMenu(const TrayIcon &icon);
    void load();
    void save();

    QPointer<TrayIcons> m_tray;
    // The IDs of all icons, including hidden ones
    QList<int> m_pinned;
    QList<int> m_unpinned;
    QMap<QString, State> m_saved;
    QString m_file;
    IconList m_pinnedIcons;
    IconList m_unpinnedIcons;
    TrayMenu m_menu;
    QTimer m_start;
    QTimer m_publish;

    QString m_screenName;
    bool m_showBattery = false;
    bool m_showVolume = false;
    bool m_showNetwork = false;
    QStringList m_hideIcons;
    bool m_useHook = true;
};
