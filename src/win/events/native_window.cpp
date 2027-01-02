#include "win/events/native_window.h"

#include <QDebug>

win::NativeWindow::NativeWindow(const wchar_t *className, Handler handler, DWORD extendedStyle)
    : m_handler(std::move(handler))
{
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = procedure;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = className;
    if (!RegisterClassW(&windowClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        qWarning().noquote() << "Could not register a window class:" << errorText();
    m_handle = CreateWindowExW(extendedStyle, className, nullptr, WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance,
                               this);
    if (m_handle == nullptr)
        qCritical().noquote() << "Could not create a native window:" << errorText();
}

win::NativeWindow::~NativeWindow()
{
    if (m_handle != nullptr) {
        SetWindowLongPtrW(m_handle, GWLP_USERDATA, 0);
        DestroyWindow(m_handle);
    }
}

LRESULT CALLBACK win::NativeWindow::procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_NCCREATE)
        SetWindowLongPtrW(window, GWLP_USERDATA,
                          LONG_PTR(reinterpret_cast<const CREATESTRUCTW *>(lParam)->lpCreateParams));
    else if (auto *self = reinterpret_cast<NativeWindow *>(GetWindowLongPtrW(window, GWLP_USERDATA))) {
        if (const auto answer = self->m_handler(message, wParam, lParam))
            return *answer;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
