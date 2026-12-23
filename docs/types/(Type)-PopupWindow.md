# PopupWindow

`import Yasb.Common` · inherits [Window](https://doc.qt.io/qt-6/qml-qtquick-window.html)

A `Window` for popups that releases its graphics memory each time it hides. Use it wherever you would use a `Window`
for a popup: a plain `Window` keeps its graphics memory after it hides. Everything else is up to you: show and hide it
with `show()`, `hide()` or `visible`, and animate it however you like.

[BackdropPopup](./(Type)-BackdropPopup) gives a popup a blurred background and places and closes it for you. Use
PopupWindow for more complex popups that draw their own shape and motion, like a panel that morphs or grows out of the
bar, or one panel shared by several widgets.

Guide: [Writing widgets](./Writing-Widgets)

## Example

This widget opens a panel while the mouse is over it. The panel grows out of the bar and stays open while the mouse is
over the widget or the panel:

```qml
// %USERPROFILE%\.config\yasb\widgets\HoverPanel\HoverPanel.qml
import QtQuick
import QtQuick.Controls
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: root

    required property BarBase bar
    readonly property Theme theme: bar.theme

    function openPanel() {
        closeTimer.stop()
        panel.place(root, bar.edge, 0, "center")
        panel.show()
        reveal.to = 1
        reveal.restart()
    }

    function closePanel() {
        reveal.to = 0
        reveal.restart()
    }

    implicitWidth: label.implicitWidth
    implicitHeight: label.implicitHeight

    // The panel is a separate window, so hide it when the widget is destroyed
    Component.onDestruction: panel.hide()

    Label {
        id: label

        anchors.verticalCenter: parent.verticalCenter
        text: "Hover me"
    }

    HoverHandler {
        id: widgetHover

        onHoveredChanged: hovered ? root.openPanel() : closeTimer.restart()
    }

    Timer {
        id: closeTimer

        interval: 300
        onTriggered: {
            if (!widgetHover.hovered && !panelHover.hovered)
                root.closePanel()
        }
    }

    PopupWindow {
        id: panel

        property real shown: 0

        width: 260
        height: 120
        // Opened on hover, so it never takes focus from the window you're working in
        flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.NoDropShadowWindowHint
            | Qt.WindowDoesNotAcceptFocus

        NumberAnimation {
            id: reveal

            target: panel
            property: "shown"
            duration: root.theme.popup.openDuration
            easing.type: Easing.OutCubic
            onFinished: {
                if (panel.shown === 0)
                    panel.hide()
            }
        }

        Rectangle {
            id: surface

            anchors.fill: parent
            radius: root.theme.popup.radius
            color: root.theme.popup.background
            border.width: 1
            border.color: root.theme.popup.border
            opacity: panel.shown
            // Grows from the bar's side
            transform: Scale {
                origin.x: surface.width / 2
                origin.y: root.bar.edge === "bottom" ? surface.height : 0
                yScale: panel.shown
            }

            HoverHandler {
                id: panelHover

                onHoveredChanged: hovered ? closeTimer.stop() : closeTimer.restart()
            }

            Label {
                anchors.centerIn: parent
                text: "Hello from the panel"
                color: root.theme.colors.text
                font.family: root.theme.popup.font.family
            }
        }
    }
}
```

The window keeps its full size the whole time, and the animation scales the rectangle inside it. Size the window for
the largest state of your popup and animate its content, so the window itself doesn't resize while it animates.

A `Label` or `Button` in a PopupWindow doesn't take the theme's font and text colour by itself, as it does in a
BackdropPopup. Without them it gets the Windows defaults, which can be dark text on a dark popup. Set `palette` on the
PopupWindow for the colours, and put the content in a `Control` with `font` set, or set both on each `Label` as the
example does.

## PopupWindow

PopupWindow has all of [Window](https://doc.qt.io/qt-6/qml-qtquick-window.html)'s properties, functions and signals.

### Properties

#### horizontalOffset, verticalOffset : real

How far `place()` moves the window, in pixels, from where it puts it next to the bar. The window still stays on screen.

Default: `0`

### Functions

#### place(item: Item, edge: string, gap: real, alignment: string)

Sets `x` and `y` to put the window next to the bar. The window is `gap` pixels past `item`, on the side away from the
bar's `edge`, which is `bar.edge`. `alignment` lines it up with `item` along the bar: `"left"`, `"center"` or
`"right"` on a top or bottom bar, `"top"`, `"center"` or `"bottom"` on a left or right bar. A value for the other kind
of bar centres it. Then `place()` adds `horizontalOffset` and `verticalOffset` and keeps the window 8 pixels inside
the screen.

### Changed defaults

PopupWindow changes these defaults of Window:

#### flags

Default: `Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.NoDropShadowWindowHint`: no frame and no
taskbar button, above other windows. Add `Qt.WindowDoesNotAcceptFocus` for a popup that opens on hover.

#### color : color

Default: `"transparent"`

#### transientParent : QtObject

Default: `null`, so the popup isn't destroyed together with the bar window.
