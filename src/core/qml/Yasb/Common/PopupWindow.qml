import QtQuick
import Yasb

// A Window for popups that gives back its graphics memory each time it hides. Use it as you would a Window: show(),
// hide(), visible and your own animations all work.
Window {
    id: popup

    // A window owned by the bar would be destroyed by Windows together with it, before QML cleans up
    transientParent: null
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.NoDropShadowWindowHint
    color: "transparent"

    // A child, not a property, so it adds no names that a popup's own could clash with
    GraphicsMemory {
        window: popup
    }
}
