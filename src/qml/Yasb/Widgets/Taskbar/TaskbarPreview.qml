pragma ComponentBehavior: Bound

import QtQuick
import Yasb
import Yasb.Common

// Shows live previews in a window that never takes the focus from the active app
PopupWindow {
    id: previewWindow

    objectName: "previewWindow"

    required property Item host
    required property TaskbarApps backend
    required property var buttonsByKey
    required property var syncModel
    required property bool allowed
    required property bool peek
    required property int previewDelay
    required property int previewWidth
    required property bool animation
    required property int animationDuration
    required property string edge
    required property bool vertical
    // Whether the apps of the hovered button and of the next button have open windows, and the key of the next button
    required property bool hoveredRunning
    required property bool pendingRunning
    required property string pendingKey
    // Colors and sizes from the settings of the taskbar
    required property color tint
    required property color textColor
    required property color secondaryTextColor
    required property color hoverColor
    required property color pressedColor
    required property real radius
    required property font titleFont
    required property font iconFont
    required property string closeIcon
    required property color closeColor
    required property color closeTextColor
    required property color attentionColor
    required property int openDuration
    required property int closeDuration

    readonly property QtObject barWindow: host.Window.window

    // The key of the button whose previews are visible, and the hovered button
    property string previewKey: ""
    property Item hovered: null
    // The button whose previews will be shown next, and the last clicked button. After a click, the previews are
    // blocked until the mouse leaves the button.
    property Item previewPending: null
    property Item clicked: null
    property rect previewAnchor
    property rect previewArea
    // The window shown by Peek, and the window that will be shown next if the mouse stays on its preview
    property int peeking: 0
    property int peekPending: 0
    property real reveal: 0
    property real blend: 1
    property string outgoingKey: ""
    property size fromSize
    property size reservedSize
    // True while waiting for a frame without content before the window is hidden
    property bool hiding: false

    function hoverButton(button: Item, entered: bool) {
        if (entered) {
            hovered = button
        } else {
            // The mouse can enter the next button before the event for leaving this one arrives
            if (hovered === button)
                hovered = null
            if (clicked === button)
                clicked = null
        }
        if (!allowed)
            return
        if (entered && hoveredRunning && clicked !== button) {
            previewHide.stop()
            previewPending = button
            // If previews are already visible, show the ones of the next button without a delay
            if (previewWindow.visible)
                showPreview()
            else
                previewShow.restart()
        } else if (hovered === null || !hoveredRunning) {
            previewShow.stop()
            if (previewWindow.visible)
                previewHide.restart()
        }
    }

    function showPreview() {
        const button = previewPending
        if (!button || !pendingRunning || button !== hovered)
            return
        const start = button.mapToGlobal(0, 0)
        const screen = host.Screen
        previewAnchor = Qt.rect(start.x, start.y, button.width, button.height)
        // Use the size of this screen, because desktopAvailableHeight includes all screens
        previewArea = Qt.rect(screen.virtualX, screen.virtualY, screen.width, screen.height)
        previewWindow.setCards(pendingKey)
        previewWindow.revealCards()
    }

    function pressButton(button: Item) {
        // Don't show its previews until the mouse has left the button
        clicked = button
        fadeOut()
    }

    // Hides the previews with the same animation as when the mouse leaves the button
    function fadeOut() {
        previewShow.stop()
        previewHide.stop()
        previewPending = null
        if (!previewWindow.visible || previewWindow.hiding) {
            dismiss()
            return
        }
        stopPeek()
        previewAnimation.to = 0
        previewAnimation.restart()
    }

    function dismiss() {
        previewShow.stop()
        previewHide.stop()
        previewPending = null
        stopPeek()
        previewAnimation.stop()
        previewWindow.reveal = 0
        previewWindow.setCards("")
        if (!previewWindow.visible) {
            hiding = false
            return
        }
        // When a window is shown again, Windows displays its last frame first. Render a frame without content before
        // hiding it, otherwise the old previews are visible for a moment the next time.
        hiding = true
        hideFallback.restart()
        previewWindow.requestUpdate()
    }

    function finishHiding() {
        if (!hiding)
            return
        hiding = false
        hideFallback.stop()
        previewWindow.hide()
    }

    // Starts Peek if the mouse stays on a preview. While Peek is active, it switches to other windows immediately.
    function peekCard(hwnd: int, entered: bool) {
        if (!peek || !backend.peekAvailable)
            return
        if (!entered) {
            if (hwnd === peekPending) {
                peekOn.stop()
                peekPending = 0
            }
            if (hwnd === peeking)
                peekOff.restart()
        } else if (peeking !== 0) {
            peekOff.stop()
            setPeek(hwnd)
        } else {
            peekOff.stop()
            peekPending = hwnd
            peekOn.restart()
        }
    }

    function setPeek(hwnd: int) {
        if (hwnd === peeking)
            return
        // DWM keeps the first window in the list above the app during Peek
        backend.peek(hwnd, [previewWindow, barWindow])
        peeking = hwnd
    }

    function stopPeek() {
        peekOn.stop()
        peekOff.stop()
        peekPending = 0
        setPeek(0)
    }

    Timer {
        id: previewShow

        interval: previewWindow.previewDelay
        onTriggered: previewWindow.showPreview()
    }

    // There is a gap between the button and its previews, so wait before hiding them
    Timer {
        id: previewHide

        interval: 300
        onTriggered: {
            if (previewWindow.visible && previewAnimation.to === 1 && !previewHover.hovered
                    && !(previewWindow.hoveredRunning && previewWindow.hovered !== previewWindow.clicked)) {
                previewWindow.stopPeek()
                previewAnimation.to = 0
                previewAnimation.restart()
            }
        }
    }

    Timer {
        id: peekOn

        interval: 400
        onTriggered: {
            if (previewWindow.visible)
                previewWindow.setPeek(previewWindow.peekPending)
            previewWindow.peekPending = 0
        }
    }

    // Wait before ending Peek, so that moving between previews doesn't show the desktop for a moment
    Timer {
        id: peekOff

        interval: 60
        onTriggered: previewWindow.setPeek(0)
    }

    // Hides the window even if no frame is rendered, for example because the bar is hidden
    Timer {
        id: hideFallback

        interval: 100
        onTriggered: previewWindow.finishHiding()
    }

    onFrameSwapped: finishHiding()

    Connections {
        target: previewWindow.barWindow

        function onVisibleChanged() {
            if (!previewWindow.host.Window.window?.visible)
                previewWindow.dismiss()
        }
    }

    ListModel {
        id: previewGroups
    }

    // The position along the bar, limited to the screen with the current size of the preview
    property real anchorPosition: previewWindow.vertical ? previewWindow.previewAnchor.y
        : previewWindow.previewAnchor.x + previewWindow.previewAnchor.width / 2
    Behavior on anchorPosition {
        enabled: previewWindow.visible && previewWindow.animation
        NumberAnimation { duration: Math.min(150, previewWindow.animationDuration); easing.type: Easing.OutCubic }
    }
    readonly property var windows: previewWindow.buttonsByKey[previewWindow.previewKey]?.windows ?? []
    readonly property int gap: 8
    readonly property int cardWidth: previewWindow.previewWidth
    readonly property int thumbHeight: Math.round(cardWidth * 9 / 16)
    readonly property int cardHeight: thumbHeight + 42
    // The number of previews in a row that fits on the screen. The rest is shown in more rows.
    readonly property int columns: columnsFor(windows.length)
    readonly property int rows: Math.max(1, Math.ceil(windows.length / columns))
    readonly property int targetWidth: columns * (cardWidth + 4) + 8
    readonly property int targetHeight: rows * (cardHeight + 4) + 8

    function columnsFor(count: int): int {
        return Math.max(1, Math.min(count, Math.floor((previewWindow.previewArea.width - 40) / (cardWidth + 4))))
    }

    function setCards(key: string) {
        if (key === previewWindow.previewKey)
            return
        switchAnimation.stop()
        const animated = key !== "" && previewWindow.animation && previewWindow.animationDuration > 0
        if (visible && animated) {
            previewWindow.stopPeek()
            fromSize = Qt.size(surface.width, surface.height)
            reservedSize = Qt.size(width, height)
            if (!outgoingKey || blend >= 0.5 || outgoingKey === key)
                outgoingKey = previewWindow.previewKey
            blend = 0
            previewWindow.previewKey = key
            previewWindow.syncModel(previewGroups, [outgoingKey, key])
            switchAnimation.start()
        } else {
            if (animated) {
                // Reserve the size before showing the window, so that a larger group doesn't resize the native window
                const count = Object.values(previewWindow.buttonsByKey).reduce((largest, button) => Math.max(largest, button.windows.length), 1)
                const columns = columnsFor(count)
                const rows = Math.ceil(count / columns)
                reservedSize = Qt.size(columns * (cardWidth + 4) + 8,
                    Math.min(rows * (cardHeight + 4) + 8, previewWindow.previewArea.height - 16))
            }
            previewWindow.previewKey = key
            finishSwitch()
        }
    }

    function finishSwitch() {
        blend = 1
        outgoingKey = ""
        if (previewWindow.previewKey === "")
            reservedSize = Qt.size(0, 0)
        previewWindow.syncModel(previewGroups, previewWindow.previewKey ? [previewWindow.previewKey] : [])
    }

    function revealCards() {
        if (visible && previewAnimation.to === 1 && !hiding)
            return
        // Cancel hiding if previews are requested again in the meantime
        hiding = false
        hideFallback.stop()
        previewAnimation.to = 1
        show()
        previewAnimation.restart()
    }

    // Hides the previews if the app has no more windows. A new window in the meantime cancels this.
    function dismissIfEmpty() {
        if (visible && windows.length === 0)
            dismiss()
    }

    onWindowsChanged: {
        // Unlike a timer, Qt.callLater does nothing if the preview has been destroyed in the meantime
        if (visible && windows.length === 0)
            Qt.callLater(previewWindow.dismissIfEmpty)
    }

    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.NoDropShadowWindowHint
        | Qt.WindowDoesNotAcceptFocus
    // The window is large enough for the old and the new previews until it is hidden
    width: Math.max(targetWidth, reservedSize.width)
    height: Math.max(targetHeight, reservedSize.height)
    x: leftFor(width)
    y: topFor(height)

    function leftFor(size: real): int {
        const anchor = previewWindow.previewAnchor
        const area = previewWindow.previewArea
        const wanted = previewWindow.edge === "left" ? anchor.x + anchor.width + gap
            : previewWindow.edge === "right" ? anchor.x - size - gap : anchorPosition - size / 2
        return Math.round(Math.max(area.x + 8, Math.min(wanted, area.x + area.width - size - 8)))
    }

    function topFor(size: real): int {
        const anchor = previewWindow.previewAnchor
        const area = previewWindow.previewArea
        const wanted = previewWindow.edge === "bottom" ? anchor.y - size - gap
            : previewWindow.edge === "top" ? anchor.y + anchor.height + gap : anchorPosition
        return Math.round(Math.max(area.y + 8, Math.min(wanted, area.y + area.height - size - 8)))
    }

    NumberAnimation {
        id: previewAnimation

        target: previewWindow
        property: "reveal"
        to: 1
        duration: previewWindow.animation ? Math.min(to === 1 ? previewWindow.openDuration : previewWindow.closeDuration, previewWindow.animationDuration) : 0
        easing.type: to === 1 ? Easing.OutCubic : Easing.InCubic
        onFinished: { if (to === 0) previewWindow.dismiss() }
    }

    NumberAnimation {
        id: switchAnimation

        target: previewWindow
        property: "blend"
        to: 1
        duration: Math.min(150, previewWindow.animationDuration)
        easing.type: Easing.OutCubic
        onFinished: previewWindow.finishSwitch()
    }

    Backdrop {
        // Attach the backdrop after the window was shown with its topmost and no-activate flags
        bar: previewWindow.visible ? previewWindow.host.Window.window : null
        item: surface
    }

    Rectangle {
        id: surface

        width: Math.round(previewWindow.fromSize.width * (1 - previewWindow.blend)
            + previewWindow.targetWidth * previewWindow.blend)
        height: Math.round(previewWindow.fromSize.height * (1 - previewWindow.blend)
            + previewWindow.targetHeight * previewWindow.blend)
        x: previewWindow.leftFor(width) - previewWindow.x
        y: previewWindow.topFor(height) - previewWindow.y
        clip: true
        radius: previewWindow.radius
        color: previewWindow.tint
        opacity: previewWindow.reveal
        scale: 0.85 + previewWindow.reveal * 0.15
        transformOrigin: previewWindow.edge === "bottom" ? Item.Bottom : previewWindow.edge === "left" ? Item.Left
            : previewWindow.edge === "right" ? Item.Right : Item.Top

        // Hovering is reported to an item and its parents. The cards are children of this item, so it stays hovered.
        HoverHandler {
            id: previewHover

            onHoveredChanged: {
                if (hovered) {
                    previewHide.stop()
                    previewWindow.revealCards()
                } else {
                    previewHide.restart()
                }
            }
        }

        Repeater {
            model: previewGroups
            delegate: PreviewCards {}
        }

        component PreviewCards: Flow {
            id: group

            required property string key
            readonly property var windows: previewWindow.buttonsByKey[key]?.windows ?? []
            readonly property var byHwnd: {
                const found = {}
                for (const window of windows)
                    found[String(window.hwnd)] = window
                return found
            }

            objectName: enabled ? "previewCards" : "outgoingPreviewCards"
            enabled: key === previewWindow.previewKey
            opacity: enabled ? previewWindow.blend : 1 - previewWindow.blend
            readonly property int columns: previewWindow.columnsFor(windows.length)
            width: columns * (previewWindow.cardWidth + 4) - 4
            height: Math.max(1, Math.ceil(windows.length / columns)) * (previewWindow.cardHeight + 4) - 4
            x: 6
            y: 6
            spacing: 4
            // Every group keeps its layout and is scaled with the panel during the crossfade
            transform: Scale {
                xScale: (surface.width - 12) / group.width
                yScale: (surface.height - 12) / group.height
            }

            onWindowsChanged: previewWindow.syncModel(cards, windows.map(window => String(window.hwnd)))
            Component.onCompleted: previewWindow.syncModel(cards, windows.map(window => String(window.hwnd)))

            ListModel {
                id: cards
            }

            Repeater {
                model: cards

                delegate: Item {
                    id: card

                    required property string key
                    readonly property var info: group.byHwnd[key] ?? null
                    readonly property int hwnd: Number(key)

                    objectName: "preview"
                    width: previewWindow.cardWidth
                    height: previewWindow.cardHeight
                    Accessible.role: Accessible.Button
                    Accessible.name: info?.title ?? ""

                    Rectangle {
                        anchors.fill: parent
                        radius: 6
                        color: card.info?.flashing ? Qt.alpha(previewWindow.attentionColor, 0.28)
                            : cardTap.pressed ? previewWindow.pressedColor : cardHover.hovered ? previewWindow.hoverColor : "transparent"
                    }

                    Image {
                        x: 6
                        y: 9
                        source: card.info?.icon ?? ""
                        width: 16
                        height: 16
                        sourceSize: Qt.size(16, 16)
                    }

                    Text {
                        x: 30
                        width: card.width - 30 - 34
                        height: 34
                        verticalAlignment: Text.AlignVCenter
                        text: card.info?.title ?? ""
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: Qt.alpha(previewWindow.textColor, 0.9)
                        font: previewWindow.titleFont
                    }

                    Rectangle {
                        id: closeButton

                        readonly property bool hovered: cardHover.hovered
                            && contains(mapFromItem(card, cardHover.point.position))

                        x: card.width - 28
                        y: 6
                        width: 22
                        height: 22
                        radius: 4
                        visible: cardHover.hovered
                        color: hovered ? previewWindow.closeColor : "transparent"

                        Text {
                            anchors.centerIn: parent
                            text: previewWindow.closeIcon
                            color: closeButton.hovered ? previewWindow.closeTextColor : previewWindow.secondaryTextColor
                            font: previewWindow.iconFont
                        }
                    }

                    Item {
                        x: 6
                        y: 34
                        width: card.width - 12
                        height: previewWindow.thumbHeight

                        WindowThumbnail {
                            readonly property real aspect: sourceWidth > 0 && sourceHeight > 0
                                ? sourceWidth / sourceHeight : parent.width / parent.height

                            anchors.centerIn: parent
                            width: Math.min(parent.width, parent.height * aspect)
                            height: width / aspect
                            hwnd: card.hwnd
                        }
                    }

                    HoverHandler {
                        id: cardHover

                        onHoveredChanged: previewWindow.peekCard(card.hwnd, hovered)
                    }

                    TapHandler {
                        id: cardTap

                        acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                        onTapped: (point, mouseButton) => {
                            if (mouseButton === Qt.MiddleButton || closeButton.hovered) {
                                previewWindow.backend.close(card.hwnd)
                            } else {
                                previewWindow.dismiss()
                                previewWindow.backend.focus(card.hwnd)
                            }
                        }
                    }
                }
            }
        }
    }
}
