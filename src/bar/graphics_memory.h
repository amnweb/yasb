#pragma once

#include "win/windows.h"

#include <QObject>
#include <QSet>

class QQuickWindow;

// Releases the graphics memory of popups, tooltips and menus when they are hidden. Bars keep theirs.
class GraphicsMemory : public QObject
{
    Q_OBJECT

public:
    explicit GraphicsMemory(QObject *parent);
    ~GraphicsMemory() override;

    // Starts watching windows that were created since the last call
    void watchWindows();

private:
    void watch(QQuickWindow *window);

    QSet<QObject *> m_windows;
    // Hidden windows whose graphics memory has been released
    QSet<QObject *> m_released;
    HWINEVENTHOOK m_hook = nullptr;
};
