#pragma once

#include "services/windows_desktops/desktops_service.h"

#include <QObject>
#include <QUrl>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

// The virtual desktops for QML, and the functions to change them
class VirtualDesktops : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // [{number, name, populated}] in the order of Task View, starting with number 1. name is empty if the desktop was
    // never renamed.
    Q_PROPERTY(QVariantList desktops READ desktops NOTIFY desktopsChanged)
    // The number of the current desktop, or 0 if Explorer doesn't respond
    Q_PROPERTY(int current READ current NOTIFY desktopsChanged)
    Q_PROPERTY(bool wallpaperSupported READ wallpaperSupported CONSTANT)
    // Whether there was an active window when readForeground() was called, and whether this window or its app is pinned
    // to all desktops
    Q_PROPERTY(bool hasWindow READ hasWindow NOTIFY foregroundChanged)
    Q_PROPERTY(bool windowPinned READ windowPinned NOTIFY foregroundChanged)
    Q_PROPERTY(bool appPinned READ appPinned NOTIFY foregroundChanged)

public:
    explicit VirtualDesktops(QObject *parent = nullptr);
    // For tests, which provide their own service
    explicit VirtualDesktops(std::shared_ptr<DesktopsService> service, QObject *parent = nullptr);

    QVariantList desktops() const { return m_desktops; }
    int current() const { return m_service->state().current; }
    bool wallpaperSupported() const { return win::VirtualDesktops::canSetWallpaper(); }
    bool hasWindow() const { return m_front.pinned.has_value(); }
    bool windowPinned() const { return m_front.pinned.value_or(win::Pinned()).window; }
    bool appPinned() const { return m_front.pinned.value_or(win::Pinned()).app; }

    // Remembers the active window. Call this before a menu takes the focus, so that its entries can use the window.
    Q_INVOKABLE void readForeground();
    Q_INVOKABLE void switchTo(int number);
    // Switches to another desktop relative to the current one and wraps around at both ends
    Q_INVOKABLE void step(int offset);
    Q_INVOKABLE void create();
    // Deletes a desktop, or the current one if number is 0. Its windows are moved to a neighboring desktop.
    Q_INVOKABLE void remove(int number);
    Q_INVOKABLE void rename(int number, const QString &name);
    // Moves the window remembered by readForeground()
    Q_INVOKABLE void moveWindowTo(int number);
    // Moves the active window. For hotkeys and clicks that don't open a menu.
    Q_INVOKABLE void moveFrontWindowTo(int number);
    Q_INVOKABLE void toggleWindowPin();
    Q_INVOKABLE void toggleAppPin();
    Q_INVOKABLE void setWallpaper(int number, const QUrl &image);
    Q_INVOKABLE void setWallpaperAll(const QUrl &image);

Q_SIGNALS:
    void desktopsChanged();
    void foregroundChanged();

private:
    void read();
    // Returns the ID of a desktop. If it doesn't exist, logs a warning that the action isn't possible.
    std::optional<QUuid> find(int number, const QString &what) const;
    void move(HWND window, int number);

    std::shared_ptr<DesktopsService> m_service;
    QVariantList m_desktops;
    DesktopsService::Front m_front;
};
