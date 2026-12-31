#pragma once

#include "services/systray/tray_source.h"

// Receives the messages for the taskbar without a hook in Explorer. Apps send them to the topmost window with the class
// name of the taskbar. This creates such a window, keeps it topmost and forwards all messages to the real taskbar.
class TrayMonitor : public TraySource
{
    Q_OBJECT

protected:
    void run() override;

private:
    std::optional<LRESULT> handle(HWND window, UINT message, WPARAM, LPARAM);
    std::optional<LRESULT> passOn(HWND window, UINT message, WPARAM, LPARAM);

    HWND m_window = nullptr;
    // The taskbar of Explorer
    HWND m_tray = nullptr;
};
