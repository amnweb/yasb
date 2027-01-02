#pragma once

#include <QVariantMap>

#include <functional>
#include <memory>

class QQmlEngine;
class QWindow;

// The main window of YASB Addons and YASB Cloud. It uses Mica, has a custom title bar and remembers its position.
class ToolWindow
{
public:
    // name is Addons or Cloud. Loads Yasb/<name>/<name>Window.qml with the given properties and shows it.
    ToolWindow(const QString &name, QVariantMap properties);
    ~ToolWindow();
    Q_DISABLE_COPY_MOVE(ToolWindow)

    // Null if the window could not be loaded. The error is in the log.
    QWindow *window() const { return m_window.get(); }

    // If the program is started again, activates this window and calls told with the arguments of the new process
    void listen(const std::function<void(const QString &)> &told);
    // Sends arguments to an already open window with this name. Returns false if there is none.
    static bool tellOpen(const QString &name, const QString &text = {});

private:
    QString m_name;
    std::unique_ptr<QQmlEngine> m_engine;
    std::unique_ptr<QWindow> m_window;
};
