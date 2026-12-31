#pragma once

#include "win/events/native_window.h"

#include <QObject>

class QQmlEngine;
class UpdateCheck;

namespace updater {
struct Release;
}

// YASB's icon in the notification area, with a native menu
class Tray : public QObject
{
    Q_OBJECT

public:
    Tray(QQmlEngine *engine, UpdateCheck *updates);
    ~Tray() override;

private:
    bool notify(DWORD action);
    void showMenu();
    void showAbout();
    // Shows a dot on the icon until YASB is updated
    void showBadge();
    void showUpdate(const updater::Release &release);

    QQmlEngine *m_engine;
    UpdateCheck *m_updates;
    HICON m_icon = nullptr;
    // Explorer sends this message to all top-level windows after a restart. The icon has to be added again then.
    UINT m_taskbarCreated;
    win::NativeWindow m_window;
};
