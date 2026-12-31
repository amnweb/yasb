pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb.AppWindow

// A larger preview of an addon that opens when the mouse rests on its card
ItemDelegate {
    id: preview

    required property AddonsState host
    property AddonCard card: null
    property var addon: ({})
    property AddonCard waiting: null
    property point waitingAt
    property point mouseAt
    // 0 is the size of the card, 1 the full size
    property real progress: 0
    property rect cardArea
    readonly property real detail: Math.max(0, 2 * progress - 1)
    readonly property real raised: mix(card?.raised ?? 1, 1)
    readonly property bool pointed: hovered || (card?.hovered ?? false)
    readonly property int edge: 8
    readonly property int fullWidth: 320
    readonly property real fullHeight: Math.round(Math.min(fullWidth + info.implicitHeight + 30,
        parent.height - 2 * edge))
    readonly property int pictureHeight: fullHeight - info.implicitHeight - 30

    function mix(from: real, to: real): real {
        return from + (to - from) * progress
    }

    function place(middle: real, size: real, room: real): real {
        return Math.round(Math.max(edge, Math.min(room - size - edge, middle - size / 2)))
    }

    function follow() {
        if (card)
            cardArea = card.mapToItem(parent, Qt.rect(0, -card.lift, card.width, card.height))
    }

    function grow() {
        if (card || !waiting?.hovered || waiting.pressed || waiting.mapToItem(parent, Qt.point(0, 0)) !== waitingAt)
            return
        addon = waiting.addon
        card = waiting
        card.previewed = true
        card.held = true
        follow()
        motion.to = 1
        motion.duration = 250
        motion.restart()
    }

    function shrink() {
        if (!card || motion.to === 0)
            return
        card.held = false
        motion.to = 0
        motion.duration = 200
        motion.restart()
    }

    function leave() {
        if (!pointed)
            shrink()
    }

    function reset() {
        motion.stop()
        if (card) {
            card.previewed = false
            card.held = false
        }
        card = null
        progress = 0
    }

    x: mix(cardArea.x, place(cardArea.x + cardArea.width / 2, fullWidth, parent.width))
    y: mix(cardArea.y, place(cardArea.y + cardArea.height / 2, fullHeight, parent.height))
    width: mix(cardArea.width, fullWidth)
    height: mix(cardArea.height, fullHeight)
    visible: card?.visible ?? false
    topPadding: 0
    bottomPadding: 0
    leftPadding: 0
    rightPadding: 0
    topInset: 0
    bottomInset: 0
    leftInset: 0
    rightInset: 0
    hoverEnabled: true
    focusPolicy: Qt.NoFocus
    onProgressChanged: follow()
    onPointedChanged: Qt.callLater(leave)
    onClicked: host.shown = addon
    onVisibleChanged: if (!visible)
        Qt.callLater(reset)

    Connections {
        target: preview.host

        // Ignore cards that move under the mouse because of scrolling
        function onMouseMoved(card: Item, position: point) {
            if (position === preview.mouseAt)
                return
            preview.mouseAt = position
            preview.waiting = card as AddonCard
            preview.waitingAt = card.mapToItem(preview.parent, Qt.point(0, 0))
            rest.restart()
        }
    }

    Timer {
        id: rest

        interval: 500
        onTriggered: preview.grow()
    }

    NumberAnimation {
        id: motion

        target: preview
        property: "progress"
        easing.type: Easing.BezierSpline
        easing.bezierCurve: [0.33, 0, 0.67, 1, 1, 1]
        onFinished: if (to === 0)
            preview.reset()
    }

    WheelHandler {
        target: null
        blocking: false
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: preview.shrink()
    }

    background: CardBackground {
        raised: preview.raised
        color: Colors.dark ? "#2a2e39" : "#ffffff"
    }

    contentItem: Item {
        clip: true

        RoundedImage {
            id: picture

            x: 1
            y: 1
            width: parent.width - 2
            height: preview.mix(158, preview.pictureHeight)
            textureSize: Qt.size((preview.fullWidth - 2) * Screen.devicePixelRatio,
                preview.pictureHeight * Screen.devicePixelRatio)
            radius: 7
            roundBottom: false
            source: preview.addon.cover ?? ""
            fill: Colors.subtleFill
            glyph: preview.host.typeGlyph(preview.addon.type ?? "")
            glyphSize: 40
            glyphColor: Colors.secondaryText
        }

        ColumnLayout {
            id: info

            x: preview.mix(12, 16)
            y: picture.height + preview.mix(12, 14)
            width: preview.fullWidth - 32
            spacing: 10

            ColumnLayout {
                Layout.rightMargin: button.width + 12
                Layout.minimumHeight: button.height
                spacing: 2

                Label {
                    Layout.fillWidth: true
                    scale: preview.mix(14 / 18, 1)
                    transformOrigin: Item.TopLeft
                    text: preview.addon.title ?? ""
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }

                Label {
                    Layout.fillWidth: true
                    opacity: preview.detail
                    text: preview.host.typeName(preview.addon.type ?? "") + "  ·  " + (preview.addon.author ?? "")
                    font.pixelSize: 12
                    color: Colors.secondaryText
                    elide: Text.ElideRight
                }
            }

            Label {
                Layout.fillWidth: true
                opacity: preview.detail
                text: preview.addon.description ?? ""
                font.pixelSize: 12
                color: Colors.secondaryText
                wrapMode: Text.Wrap
            }
        }

        Button {
            id: button

            anchors.right: parent.right
            anchors.rightMargin: 16
            y: info.y
            opacity: preview.detail
            focusPolicy: Qt.NoFocus
            highlighted: true
            text: qsTr("View")
            onClicked: preview.clicked()
        }
    }
}
