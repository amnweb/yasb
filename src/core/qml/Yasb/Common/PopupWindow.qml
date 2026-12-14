import QtQuick
import Yasb

// A Window for popups that gives back its graphics memory each time it hides. Use it as you would a Window: show(),
// hide(), visible and your own animations all work.
Window {
    id: popup

    // How far place() moves the window from where it puts it next to the bar
    property real horizontalOffset: 0
    property real verticalOffset: 0

    // Puts the window `gap` past `item` on the side away from the bar's `edge`, lined up with it by `alignment`:
    // "left" or "right" on a horizontal bar, "top" or "bottom" on a vertical one, centred for anything else. Then it
    // adds the offsets and keeps the window 8 px inside the screen.
    function place(item: Item, edge: string, gap: real, alignment: string) {
        const start = item.mapToGlobal(0, 0)
        let px
        let py

        // Away from the bar
        switch (edge) {
        case "left":
            px = start.x + item.width + gap
            break
        case "right":
            px = start.x - width - gap
            break
        case "bottom":
            py = start.y - height - gap
            break
        default:
            py = start.y + item.height + gap
            break
        }

        // Along the bar
        if (edge === "left" || edge === "right") {
            if (alignment === "top")
                py = start.y
            else if (alignment === "bottom")
                py = start.y + item.height - height
            else
                py = start.y + (item.height - height) / 2
        } else {
            if (alignment === "left")
                px = start.x
            else if (alignment === "right")
                px = start.x + item.width - width
            else
                px = start.x + (item.width - width) / 2
        }

        const screen = item.Screen
        x = Math.round(Math.max(screen.virtualX + 8,
            Math.min(px + horizontalOffset, screen.virtualX + screen.width - width - 8)))
        y = Math.round(Math.max(screen.virtualY + 8,
            Math.min(py + verticalOffset, screen.virtualY + screen.desktopAvailableHeight - height - 8)))
    }

    // A window owned by the bar would be destroyed by Windows together with it, before QML cleans up
    transientParent: null
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.NoDropShadowWindowHint
    color: "transparent"

    // A child, not a property, so it adds no names that a popup's own could clash with
    GraphicsMemory {
        window: popup
    }
}
