pragma ComponentBehavior: Bound

import QtQuick
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

// Shows all open windows in a row, ordered by when they were last used. It is opened with a click on the icon or with
// the hotkey.
Item {
    id: switcher

    component Settings: QtObject {
        required property Theme theme

        // A hotkey that opens the switcher, for example "alt+w". Hotkeys with a modifier work like Alt+Tab: hold Alt,
        // press W to select the next window and release Alt to switch to it.
        property string hotkey: ""
        // The screen on which the hotkey opens the popup: active, cursor or primary
        property string hotkeyScreen: "active"
        // Size of the icons in pixels. If previews are on, a small icon is shown next to the title instead.
        property int appIconSize: 48
        property int previewIconSize: 16
        // Maximum number of windows in the row before it scrolls, at least 1. The row never uses more than 90% of the
        // screen.
        property int maxVisibleApps: 8
        // Show the title of the selected window below the row
        property bool showTitle: true
        // Show a live preview of each window below its title
        property bool preview: false
        // Width of the previews in pixels (100 to 360). The height is 9/16 of the width.
        property int previewWidth: 240
        // Icon on the bar, using iconFont and the text color
        property string icon: "\uf156"
        property int iconSize: theme.bar.iconFont.pixelSize

        property color textColor: theme.colors.text
        // Icons use the icon font of the theme. Properties set here override it.
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
        // The popup. Defaults to the colors of the theme.
        property color popupColor: theme.popup.background
        property color popupBorderColor: theme.popup.border
        property color popupTextColor: theme.colors.text
        property color popupDividerColor: theme.colors.divider
        property color popupSelectedColor: theme.colors.selected
        property color accentColor: theme.colors.accent
        property real popupRadius: theme.popup.radius
        property int popupOpenDuration: theme.popup.openDuration
        property int popupCloseDuration: theme.popup.closeDuration
        // Padding of the popup, spacing between the windows, padding of each window and border width of the selected
        // window, in pixels
        property int popupPadding: 10
        property int itemSpacing: 5
        property int itemPadding: 10
        property real itemRadius: 8
        property int selectionBorderWidth: 2
        // Font of the titles when previews are on. Defaults to the font family of the theme.
        property font popupFont
        popupFont.family: theme.popup.font.family
        popupFont.pixelSize: 13
        // Show the title of the selected window below the row
        property font windowTitleFont
        windowTitleFont.family: theme.popup.font.family
        windowTitleFont.pixelSize: 12
        windowTitleFont.weight: 600
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: switcher.theme
    }

    // The handles of the shown windows, in the order they had when the switcher was opened
    property var order: []
    property int current: -1
    // The modifiers that were held when the switcher was opened, for example with "alt+w". Releasing them switches to
    // the selected window.
    property int holdModifiers: 0
    // The last position of the mouse. If the popup opens below the mouse, a window is only selected when the mouse
    // moves.
    property point cursor: Qt.point(-1, -1)

    readonly property var byHwnd: {
        const windows = {}
        for (const window of windowList.windows)
            windows[window.hwnd] = window
        return windows
    }
    readonly property real cellWidth: (settings.preview ? settings.previewWidth : settings.appIconSize) + 2 * (settings.itemPadding + settings.selectionBorderWidth + settings.itemSpacing)
    readonly property real cellHeight: (settings.preview ? Math.max(settings.previewIconSize, previewMetrics.height) + 6 + Math.round(settings.previewWidth * 9 / 16)
        : settings.appIconSize) + 2 * (settings.itemPadding + settings.selectionBorderWidth + settings.itemSpacing)
    readonly property int visibleCount: Math.max(1, Math.min(order.length, settings.maxVisibleApps,
        Math.floor((popup.screen.width * 0.95 - 2 * settings.popupPadding) / cellWidth)))

    implicitWidth: label.width
    implicitHeight: label.height

    // Opens the popup on the screen with this name, or on the one of the bar if the name is empty
    function toggle(screenName: string) {
        if (popup.visible && !popup.closing) {
            if (holdModifiers && order.length)
                select((current + 1) % order.length, false)
            else
                popup.close()
            return
        }
        popup.screenName = screenName
        holdModifiers = windowList.keyboardModifiers()
        // If the hotkey is pressed very briefly, the modifiers are released before the popup gets keyboard input
        if (open() && holdModifiers)
            Qt.callLater(switchIfReleased)
    }

    function open(): bool {
        const windows = windowList.windows
        if (!windows.length)
            return false
        order = windows.map(window => window.hwnd)
        // Start with the window behind the active one. Check this before the popup becomes the active window.
        const start = order.length > 1 && windowList.inFront(order[0]) ? 1 : 0
        current = -1
        cursor = Qt.point(-1, -1)
        popup.open()
        windowList.takeFocus(popup.window)
        keys.forceActiveFocus()
        select(start, false)
        return true
    }

    function select(index: int, byMouse: bool) {
        if (index < 0 || index >= order.length)
            return
        current = index
        if (!byMouse) {
            row.forceLayout()
            row.positionViewAtIndex(index, ListView.Contain)
        }
    }

    function switchIfReleased() {
        if (!holdModifiers || windowList.keyboardModifiers() & holdModifiers)
            return
        if (current >= 0 && current < order.length)
            switchTo(order[current])
    }

    function switchTo(hwnd: int) {
        holdModifiers = 0
        popup.close()
        windowList.switchTo(hwnd)
    }

    function closeWindow(hwnd: int) {
        windowList.close(hwnd)
        const index = order.indexOf(hwnd)
        if (index >= 0)
            keep(order.filter(other => other !== hwnd), Math.min(index, order.length - 2))
    }

    // Only keeps these windows and selects the one at index. Closes the switcher if there are none left.
    function keep(hwnds: var, index: int) {
        order = hwnds
        if (!hwnds.length)
            popup.close()
        else
            select(Math.max(0, index), false)
    }

    TextMetrics {
        id: previewMetrics

        font: switcher.settings.popupFont
        text: "Hg"
    }

    Text {
        id: label

        x: Math.max(0, Math.round((parent.width - width) / 2))
        y: Math.round((parent.height - height) / 2)
        width: switcher.settings.iconSize
        height: switcher.settings.iconSize
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        text: switcher.settings.icon
        color: switcher.settings.textColor
        font.family: switcher.settings.iconFont.family
        font.weight: switcher.settings.iconFont.weight
        font.variableAxes: switcher.settings.iconFont.variableAxes
        font.pixelSize: switcher.settings.iconSize
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: switcher.toggle("")
    }

    Hotkey {
        keys: switcher.settings.hotkey
        screen: switcher.settings.hotkeyScreen
        onActivated: screenName => switcher.toggle(screenName)
    }

    WindowList {
        id: windowList

        // Remove windows that were closed while the switcher is open
        onWindowsChanged: {
            if (!popup.visible)
                return
            const live = new Set(windowList.windows.map(window => window.hwnd))
            const kept = switcher.order.filter(hwnd => live.has(hwnd))
            if (kept.length === switcher.order.length)
                return
            const selected = kept.indexOf(switcher.order[switcher.current])
            switcher.keep(kept, selected >= 0 ? selected : Math.min(switcher.current, kept.length - 1))
        }
    }

    Component.onDestruction: popup.hide()

    BackdropPopup {
        id: popup

        property real reveal: 0

        title: "Window Switcher"
        width: surface.implicitWidth
        height: surface.implicitHeight
        x: Math.round(screen.virtualX + (screen.width - width) / 2)
        y: Math.round(screen.virtualY + (screen.height - height) / 2)
        anchor: switcher
        font: switcher.settings.popupFont
        theme: switcher.theme
        backdropItem: surface
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: switcher.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: switcher.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible) {
                reveal = 0
                switcher.holdModifiers = 0
                // Clearing the list also releases the thumbnails
                switcher.order = []
                switcher.current = -1
            }
        }

        Rectangle {
            id: surface

            anchors.fill: parent
            implicitWidth: content.implicitWidth + 2 * switcher.settings.popupPadding
            implicitHeight: content.implicitHeight + 2 * switcher.settings.popupPadding
            radius: switcher.settings.popupRadius
            color: switcher.settings.popupColor
            border.width: 1
            border.color: switcher.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            // Ignore keys and clicks while the popup fades out
            enabled: !popup.closing

            // A notch of the mouse wheel scrolls by one window
            WheelHandler {
                onWheel: event => {
                    const step = event.angleDelta.y < 0 ? switcher.cellWidth : -switcher.cellWidth
                    row.contentX = Math.max(0, Math.min(row.contentWidth - row.width, row.contentX + step))
                }
            }

            Item {
                id: keys

                focus: true
                Keys.onPressed: event => {
                    const last = switcher.order.length - 1
                    if (event.key === Qt.Key_Escape) {
                        switcher.holdModifiers = 0
                        popup.close()
                    } else if (event.key === Qt.Key_Right) {
                        switcher.select(Math.min(switcher.current + 1, last), false)
                    } else if (event.key === Qt.Key_Left) {
                        switcher.select(Math.max(switcher.current - 1, 0), false)
                    } else if (event.key === Qt.Key_Delete) {
                        if (switcher.current >= 0)
                            switcher.closeWindow(switcher.order[switcher.current])
                    } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                        if (switcher.current >= 0)
                            switcher.switchTo(switcher.order[switcher.current])
                    } else {
                        return
                    }
                    event.accepted = true
                }
                Keys.onReleased: switcher.switchIfReleased()
            }

            Column {
                id: content

                x: switcher.settings.popupPadding
                y: switcher.settings.popupPadding

                ListView {
                    id: row

                    width: switcher.cellWidth * switcher.visibleCount
                    height: switcher.cellHeight
                    orientation: ListView.Horizontal
                    interactive: false
                    clip: true
                    model: switcher.order

                    delegate: Item {
                        id: cell

                        required property int modelData
                        required property int index
                        readonly property var window: switcher.byHwnd[modelData] ?? null
                        readonly property bool selected: index === switcher.current

                        width: switcher.cellWidth
                        height: switcher.cellHeight

                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: switcher.settings.itemSpacing
                            radius: switcher.settings.itemRadius
                            color: cell.selected ? switcher.settings.popupSelectedColor : "transparent"
                            border.width: switcher.settings.selectionBorderWidth
                            border.color: cell.selected ? switcher.settings.accentColor : "transparent"

                            Image {
                                visible: !switcher.settings.preview
                                anchors.centerIn: parent
                                width: switcher.settings.appIconSize
                                height: switcher.settings.appIconSize
                                sourceSize: Qt.size(switcher.settings.appIconSize, switcher.settings.appIconSize)
                                source: !switcher.settings.preview ? cell.window?.icon ?? "" : ""
                            }

                            Column {
                                visible: switcher.settings.preview
                                x: switcher.settings.itemPadding + switcher.settings.selectionBorderWidth
                                y: switcher.settings.itemPadding + switcher.settings.selectionBorderWidth
                                spacing: 6

                                Row {
                                    width: switcher.settings.previewWidth
                                    height: Math.max(switcher.settings.previewIconSize, previewMetrics.height)
                                    spacing: 6

                                    Image {
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: switcher.settings.previewIconSize
                                        height: switcher.settings.previewIconSize
                                        sourceSize: Qt.size(switcher.settings.previewIconSize, switcher.settings.previewIconSize)
                                        source: switcher.settings.preview ? cell.window?.icon ?? "" : ""
                                    }

                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: parent.width - switcher.settings.previewIconSize - parent.spacing
                                        text: cell.window?.title ?? ""
                                        color: switcher.settings.popupTextColor
                                        font: switcher.settings.popupFont
                                        elide: Text.ElideRight
                                    }
                                }

                                Item {
                                    width: switcher.settings.previewWidth
                                    height: Math.round(switcher.settings.previewWidth * 9 / 16)

                                    WindowThumbnail {
                                        readonly property real aspect: sourceWidth > 0 && sourceHeight > 0
                                            ? sourceWidth / sourceHeight : parent.width / parent.height

                                        anchors.centerIn: parent
                                        width: Math.min(parent.width, parent.height * aspect)
                                        height: width / aspect
                                        hwnd: switcher.settings.preview ? cell.modelData : 0
                                    }
                                }
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onPositionChanged: mouse => {
                                const point = mapToGlobal(mouse.x, mouse.y)
                                const moved = switcher.cursor.x >= 0 && (point.x !== switcher.cursor.x || point.y !== switcher.cursor.y)
                                switcher.cursor = point
                                if (moved && !cell.selected)
                                    switcher.select(cell.index, true)
                            }
                            onClicked: mouse => {
                                if (mouse.button === Qt.RightButton)
                                    switcher.closeWindow(cell.modelData)
                                else
                                    switcher.switchTo(cell.modelData)
                            }
                        }
                    }
                }

                Item {
                    visible: switcher.settings.showTitle
                    width: row.width
                    height: 10
                }

                Rectangle {
                    visible: switcher.settings.showTitle
                    width: row.width
                    height: 1
                    color: switcher.settings.popupDividerColor
                }

                Text {
                    visible: switcher.settings.showTitle
                    width: row.width
                    topPadding: 10
                    bottomPadding: 5
                    leftPadding: 10
                    rightPadding: 10
                    horizontalAlignment: Text.AlignHCenter
                    text: switcher.byHwnd[switcher.order[switcher.current]]?.title ?? " "
                    color: switcher.settings.popupTextColor
                    font: switcher.settings.windowTitleFont
                    elide: Text.ElideRight
                }
            }
        }
    }
}
