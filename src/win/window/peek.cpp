#include "win/window/peek.h"

#include <QDebug>

#include <dwmapi.h>

namespace {

using ActivateLivePreview = HRESULT(WINAPI *)(BOOL activate, HWND window, HWND under, UINT trigger, const RECT *);
// Tells the shell that Peek was started from a taskbar thumbnail
constexpr UINT TRIGGER_TASKBAR = 3;

// Returns DwmpActivateLivePreview, which is only exported by number
ActivateLivePreview activateLivePreview()
{
    static const auto function = reinterpret_cast<ActivateLivePreview>(
        reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"dwmapi.dll"), MAKEINTRESOURCEA(113))));
    return function;
}

} // namespace

bool win::canPeek()
{
    return activateLivePreview() != nullptr;
}

void win::peek(HWND window, HWND under)
{
    if (!canPeek())
        return;
    const HRESULT result = activateLivePreview()(window != nullptr, window, under, TRIGGER_TASKBAR, nullptr);
    if (result != S_OK)
        qWarning().noquote() << "Could not peek at a window:" << errorText(DWORD(result));
}

void win::keepInPeek(HWND window)
{
    const BOOL excluded = TRUE;
    const HRESULT result = DwmSetWindowAttribute(window, DWMWA_EXCLUDED_FROM_PEEK, &excluded, sizeof excluded);
    if (FAILED(result))
        qWarning().noquote() << "Could not keep a window visible in Peek:" << errorText(DWORD(result));
}
