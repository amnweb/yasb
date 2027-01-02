#pragma once

#include <QObject>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

class KomorebiFeed;

// The komorebi workspaces on the monitor of a bar. It can also switch between them.
class KomorebiWorkspacesModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // The screen of the bar. If it is empty, the primary screen is used.
    Q_PROPERTY(QString screenName MEMBER m_screenName NOTIFY settingsChanged)
    // Which workspaces show the icons of their windows: {enabledPopulated, enabledActive, maxIcons, hideDuplicates,
    // hideFloating}
    Q_PROPERTY(QVariantMap appIcons MEMBER m_appIcons NOTIFY settingsChanged)
    // Whether komorebi is running and its state has been received
    Q_PROPERTY(bool connected READ connected NOTIFY dataChanged)
    // The index of the monitor in komorebi, or -1 if it doesn't manage this monitor
    Q_PROPERTY(int monitorIndex READ monitorIndex NOTIFY dataChanged)
    // Whether new windows are floating
    Q_PROPERTY(bool floatOverride READ floatOverride NOTIFY dataChanged)
    // While paused, komorebi doesn't manage windows or switch workspaces
    Q_PROPERTY(bool paused READ paused NOTIFY dataChanged)
    // In the order of komorebi: {index, name, active, focused, populated, windowCount, layout, layer, tile, monocle,
    // maximized, icons}. name is empty if the workspace has none. active is true for the visible workspace of the
    // monitor, and focused only if the monitor is focused as well. layout is the name of the layout in komorebi, for
    // example BSP, or Custom. layer is Tiling or Floating. icons contains {hwnd, title, source}.
    Q_PROPERTY(QVariantList workspaces READ workspaces NOTIFY dataChanged)

public:
    explicit KomorebiWorkspacesModel(QObject *parent = nullptr);

    bool connected() const { return m_data.connected; }
    int monitorIndex() const { return m_data.monitor; }
    bool floatOverride() const { return m_data.floatOverride; }
    bool paused() const { return m_data.paused; }
    QVariantList workspaces() const { return m_data.workspaces; }

    Q_INVOKABLE void activateWorkspace(int index);
    // Switches to the previous workspace if delta is positive (scrolling up), otherwise to the next one. It wraps
    // around at both ends.
    Q_INVOKABLE void switchWorkspace(int delta);

Q_SIGNALS:
    void dataChanged();
    void settingsChanged();

private:
    struct Data
    {
        bool connected = false;
        int monitor = -1;
        bool floatOverride = false;
        bool paused = false;
        QVariantList workspaces;

        bool operator==(const Data &) const = default;
    };

    void publish();
    Data read() const;

    QString m_screenName;
    QVariantMap m_appIcons;
    std::shared_ptr<KomorebiFeed> m_feed;
    Data m_data;
};
