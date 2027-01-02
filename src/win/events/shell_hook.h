#pragma once

#include "win/windows.h"

#include <QObject>

#include <memory>

namespace win {

class NativeWindow;

// Receives the shell messages about windows of other apps, for example HSHELL_WINDOWACTIVATED
class ShellHook : public QObject
{
    Q_OBJECT

public:
    static ShellHook *instance();
    ~ShellHook() override;

Q_SIGNALS:
    void triggered(int code, HWND window);

private:
    explicit ShellHook(QObject *parent);

    std::unique_ptr<NativeWindow> m_window;
};

} // namespace win
