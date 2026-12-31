import QtQuick

// A window for popups. place() moves it next to the bar. Everything else works like in a normal Window.
Window {
    // Additional offset from the position that place() calculates
    property real horizontalOffset: 0
    property real verticalOffset: 0

    // Places the window next to `item`, with a distance of `gap` and on the side facing away from the screen edge in
    // `edge`. `alignment` sets how both are aligned: "left" or "right" on a horizontal bar, "top" or "bottom" on a
    // vertical bar. Any other value centers the window. After adding the offsets, the window is moved so that it stays
    // 8 px inside the screen.
    function place(item: Item, edge: string, gap: real, alignment: string) {
        const start = item.mapToGlobal(0, 0)
        let px
        let py

        // The position across the bar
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

        // The position along the bar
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

    // Don't set the bar as the owner. Windows would destroy this window together with the bar, before QML can clean up.
    transientParent: null
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.NoDropShadowWindowHint
    color: "transparent"
}
