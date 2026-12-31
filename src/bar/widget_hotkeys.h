#pragma once

#include "win/events/hotkeys.h"

#include <QList>

class BarWindow;

// Registers the Hotkey elements of the widgets, and activates them on the bar of the screen they target. If this screen
// has no bar, the bar on the primary screen is used, or the first one.
class WidgetHotkeys
{
public:
    WidgetHotkeys();

    void set(const QList<BarWindow *> &bars);
    void clear();
    // Triggers all hotkeys with this key combination, as if it was pressed
    void press(const win::KeyCombination &pressed);

private:
    struct Binding
    {
        win::KeyCombination keys;
        QString screen;
    };

    win::Hotkeys m_hotkeys;
    QList<Binding> m_bindings;
    QList<BarWindow *> m_bars;
};
