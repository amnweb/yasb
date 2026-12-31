#pragma once

#include "win/windows.h"

#include <functional>
#include <optional>

namespace win {

// A hidden top-level window for messages that Windows sends to a window: clicks on the tray icon, hotkeys and shell
// events. Unlike the event loop of Qt, its window procedure is also called while a menu is open.
class NativeWindow
{
public:
    using Handler = std::function<std::optional<LRESULT>(UINT message, WPARAM, LPARAM)>;

    // extendedStyle contains WS_EX_... flags
    NativeWindow(const wchar_t *className, Handler handler, DWORD extendedStyle = 0);
    ~NativeWindow();
    Q_DISABLE_COPY_MOVE(NativeWindow)

    // Null if the window could not be created. The error is logged.
    HWND handle() const { return m_handle; }

private:
    static LRESULT CALLBACK procedure(HWND, UINT, WPARAM, LPARAM);

    Handler m_handler;
    HWND m_handle = nullptr;
};

} // namespace win
