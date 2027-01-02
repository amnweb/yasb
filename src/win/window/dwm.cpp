#include "win/window/dwm.h"

#include <QDebug>

#include <dwmapi.h>
#include <uxtheme.h>

namespace {

// DWMWA_SYSTEMBACKDROP_TYPE, which is used for Mica, is available since Windows 11 22H2
constexpr int MICA_BUILD = 22621;

// uxtheme.dll only exports these functions by number
struct DarkMenus
{
    enum Mode { AllowDark = 1 };
    using AllowForWindow = bool(WINAPI *)(HWND, bool);
    using SetMode = int(WINAPI *)(int);
    using Flush = void(WINAPI *)();

    AllowForWindow allowForWindow = nullptr;
    SetMode setMode = nullptr;
    Flush flush = nullptr;

    DarkMenus()
    {
        const HMODULE theme = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (theme == nullptr)
            return;
        allowForWindow = reinterpret_cast<AllowForWindow>(GetProcAddress(theme, MAKEINTRESOURCEA(133)));
        setMode = reinterpret_cast<SetMode>(GetProcAddress(theme, MAKEINTRESOURCEA(135)));
        flush = reinterpret_cast<Flush>(GetProcAddress(theme, MAKEINTRESOURCEA(136)));
    }

    bool available() const { return allowForWindow && setMode && flush; }
};

const DarkMenus &darkMenus()
{
    static const DarkMenus menus;
    return menus;
}

} // namespace

bool win::enableMica(HWND window)
{
    if (build() < MICA_BUILD)
        return false;
    // Mica is only visible in the area of the window frame, so extend it to the whole window
    const MARGINS everywhere{-1, -1, -1, -1};
    DwmExtendFrameIntoClientArea(window, &everywhere);
    const DWM_SYSTEMBACKDROP_TYPE backdrop = DWMSBT_MAINWINDOW;
    const HRESULT result = DwmSetWindowAttribute(window, DWMWA_SYSTEMBACKDROP_TYPE, &backdrop, sizeof backdrop);
    if (FAILED(result))
        qWarning().noquote() << "Could not enable Mica:" << errorText(DWORD(result));
    return SUCCEEDED(result);
}

void win::allowDarkMenus(HWND window)
{
    if (!darkMenus().available()) {
        qWarning() << "Dark menus are unavailable, YASB's menus stay light";
        return;
    }
    darkMenus().setMode(DarkMenus::AllowDark);
    darkMenus().allowForWindow(window, true);
    darkMenus().flush();
}

void win::refreshMenuTheme()
{
    if (darkMenus().available())
        darkMenus().flush();
}
