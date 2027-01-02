import QtQuick
import QtQuick.Controls
import Yasb
import Yasb.Themes

// A popup in its own window. If the bar has a backdrop, the area behind `backdropItem` is blurred. `x`, `y`, `width`
// and `height` are screen coordinates of the popup. It closes on Escape, when it loses focus, or when the bar is
// clicked outside of `anchor`.
QtObject {
    id: popup

    property real x: 0
    property real y: 0
    property real width: 0
    property real height: 0
    // The item that opens the popup, usually the widget. Clicking it while the popup is open closes the popup.
    property Item anchor: null
    // The name of the screen for the popup, for example the one a Hotkey reports. Empty for the screen of `anchor`.
    property string screenName: ""
    // The size and position of this screen, with the properties of Qt's Screen
    readonly property var screen: Application.screens.find(item => item.name === screenName) ?? anchor?.Screen ?? popupWindow.screen
    // The theme of the widget. Controls in the popup use its accent and text colors.
    required property Theme theme
    // The font for all labels and controls in the popup, usually popupFont of the widget
    property font font
    // The item with the blur. Changes of its position, size, radius and opacity are followed.
    property Item backdropItem: null
    // Optional animations. `enter` runs when the popup opens and `exit` before it is hidden.
    property Animation enter: null
    property Animation exit: null
    // A pinned popup stays open when it loses focus or the bar is clicked. close() and Escape still close it.
    property bool pinned: false
    // Additional offset from the position that place() calculates
    property real horizontalOffset: 0
    property real verticalOffset: 0
    // True while `exit` is running
    property bool closing: false
    // True while the popup opens, because Windows can briefly take the focus away during that time
    property bool opening: false
    property alias visible: popupWindow.visible
    property alias title: popupWindow.title
    property alias color: popupWindow.color

    default property alias content: body.data

    // The window is larger than the content, so that small animations don't resize the native window. It never shrinks
    // while it is open or when it is opened again. Only the visible content gets smaller.
    property real windowWidth: 0
    property real windowHeight: 0
    // The position of the popup relative to its anchor. The extra space of the window is on this side.
    property string side: "below"

    // The bar window that contains the anchor
    readonly property QtObject bar: anchor?.Window.window ?? null

    readonly property Backdrop backdrop: Backdrop {
        bar: popup.anchor?.Window.window ?? null
        item: popup.backdropItem
    }

    readonly property Window window: Window {
        id: popupWindow

        readonly property real roomX: Math.round(popup.side === "left" ? popup.windowWidth - popup.width
            : popup.side === "right" ? 0 : (popup.windowWidth - popup.width) / 2)
        readonly property real roomY: Math.round(popup.side === "above" ? popup.windowHeight - popup.height
            : popup.side === "below" ? 0 : (popup.windowHeight - popup.height) / 2)
        readonly property rect frame: Qt.rect(Math.round(popup.x) - roomX, Math.round(popup.y) - roomY,
            Math.ceil(Math.max(popup.windowWidth, popup.width)), Math.ceil(Math.max(popup.windowHeight, popup.height)))

        // Don't set the bar as the owner. Windows would destroy this window together with the bar, before QML can clean
        // up.
        transientParent: null
        flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.NoDropShadowWindowHint
        color: "transparent"
        // Only set the active and inactive colors, so that disabled controls keep the ones from the style
        palette.active.accent: popup.theme.colors.accent
        palette.active.text: popup.theme.colors.text
        palette.active.windowText: popup.theme.colors.text
        palette.active.buttonText: popup.theme.colors.text
        palette.inactive.accent: popup.theme.colors.accent
        palette.inactive.text: popup.theme.colors.text
        palette.inactive.windowText: popup.theme.colors.text
        palette.inactive.buttonText: popup.theme.colors.text
        x: frame.x
        y: frame.y
        width: frame.width
        height: frame.height

        onActiveChanged: {
            if (!active && !popup.opening && !popup.pinned) {
                Qt.callLater(() => {
                    if (popupWindow.visible && !popupWindow.active && !popup.opening && !popup.pinned && !popup.anchor?.Window.active)
                        popup.close()
                })
            }
        }
        // The default action of close() would destroy the native window together with the blur
        onClosing: event => {
            event.accepted = false
            popup.close()
        }
        onVisibleChanged: {
            if (!visible)
                popup.closing = false
        }

        // A click in the extra space around the popup counts as a click outside
        MouseArea {
            anchors.fill: parent
            onPressed: mouse => {
                mouse.accepted = false
                if (!popup.pinned && !body.contains(mapToItem(body, mouse.x, mouse.y)))
                    popup.close()
            }
        }

        // Use a Control, so that all labels and controls in the popup inherit the font
        Control {
            id: body

            font: popup.font
            x: popupWindow.roomX
            y: popupWindow.roomY
            width: popup.width
            height: popup.height
        }

        Shortcut {
            sequence: "Escape"
            enabled: popupWindow.visible
            onActivated: popup.close()
        }
    }

    function open() {
        exit?.stop()
        closing = false
        opening = true
        side = sideOfAnchor()
        makeRoom()
        // Windows only rescales visible windows. If the scale changed while the window was hidden, update its size
        // here.
        popupWindow.setWidth(popupWindow.frame.width)
        popupWindow.setHeight(popupWindow.frame.height)
        popupWindow.setX(popupWindow.frame.x)
        popupWindow.setY(popupWindow.frame.y)
        popupWindow.show()
        popupWindow.requestActivate()
        enter?.restart()
        Qt.callLater(() => opening = false)
    }

    function close() {
        if (!popupWindow.visible || closing)
            return
        enter?.stop()
        if (exit) {
            closing = true
            exit.restart()
        } else {
            popupWindow.hide()
        }
    }


    function hide() {
        popupWindow.hide()
    }

    // Places the popup next to `item`, with a distance of `gap` and on the side facing away from the screen edge in
    // `edge`. `alignment` sets how it is aligned with `anchor`: "left" or "right" on a horizontal bar, "top" or
    // "bottom" on a vertical bar. Any other value centers it. After adding the offsets, the popup is moved so that it
    // stays 8 px inside the screen.
    function place(item: Item, edge: string, gap: real, alignment: string) {
        const start = item.mapToGlobal(0, 0)
        const line = anchor ?? item
        const lineStart = line.mapToGlobal(0, 0)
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
                py = lineStart.y
            else if (alignment === "bottom")
                py = lineStart.y + line.height - height
            else
                py = lineStart.y + (line.height - height) / 2
        } else {
            if (alignment === "left")
                px = lineStart.x
            else if (alignment === "right")
                px = lineStart.x + line.width - width
            else
                px = lineStart.x + (line.width - width) / 2
        }

        const screen = item.Screen
        x = Math.round(Math.max(screen.virtualX + 8,
            Math.min(px + horizontalOffset, screen.virtualX + screen.width - width - 8)))
        y = Math.round(Math.max(screen.virtualY + 8,
            Math.min(py + verticalOffset, screen.virtualY + screen.desktopAvailableHeight - height - 8)))
    }

    function sideOfAnchor(): string {
        if (!anchor)
            return "below"
        const start = anchor.mapToGlobal(0, 0)
        if (y >= start.y + anchor.height)
            return "below"
        if (y + height <= start.y)
            return "above"
        return x >= start.x + anchor.width ? "right" : "left"
    }

    function makeRoom() {
        const paddedWidth = Math.max(width, Math.min(width + 100, screen ? screen.width : width + 100))
        const paddedHeight = Math.max(height, Math.min(height + 100, screen ? screen.height : height + 100))
        if (!popupWindow.visible) {
            windowWidth = Math.max(windowWidth, paddedWidth)
            windowHeight = Math.max(windowHeight, paddedHeight)
            return
        }
        if (width > windowWidth)
            windowWidth = Math.max(paddedWidth, Math.min(windowWidth * 2, screen ? screen.width : paddedWidth))
        if (height > windowHeight)
            windowHeight = Math.max(paddedHeight, Math.min(windowHeight * 2, screen ? screen.height : paddedHeight))
    }

    onWidthChanged: makeRoom()
    onHeightChanged: makeRoom()

    property Connections exitFinished: Connections {
        target: popup.exit

        function onFinished() {
            if (popup.closing)
                popupWindow.hide()
        }
    }

    // Clicking the bar doesn't change the focus, so onActiveChanged isn't enough to detect these clicks
    property Connections barPressed: Connections {
        target: popup.bar
        ignoreUnknownSignals: true

        function onPressed(position: point) {
            const anchor = popup.anchor
            if (popupWindow.visible && !popup.pinned && !(anchor && anchor.contains(anchor.mapFromItem(null, position))))
                popup.close()
        }
    }
}
