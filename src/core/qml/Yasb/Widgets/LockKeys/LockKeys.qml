pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: lockKeysWidget

    component Settings: QtObject {
        required property Theme theme

        property bool showCapsLock: true
        property bool showNumLock: true
        property bool showScrollLock: true
        property bool hideWhenOff: false
        property string capsLabel: "CAPS"
        property string numLabel: "NUM"
        property string scrollLabel: "SCRL"
        property string icon: "\ue765"
        property int iconSize: theme.bar.iconFont.pixelSize
        property int intervalMs: 250
        property bool tooltip: true
        property string hotkey: ""
        property int popupWidth: 260
        property string popupAlignment: "center"
        property color onColor: theme.colors.accent
        property color offColor: theme.colors.textTertiary
        property color textColor: theme.colors.text
        property font font
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
        property color popupColor: theme.popup.background
        property color popupBorderColor: theme.popup.border
        property color popupTextColor: theme.colors.text
        property color popupSecondaryTextColor: theme.colors.textSecondary
        property color popupDividerColor: theme.colors.divider
        property color popupHoverColor: theme.colors.hover
        property real popupRadius: theme.popup.radius
        property real popupGap: theme.popup.gap
        property int popupOpenDuration: theme.popup.openDuration
        property int popupCloseDuration: theme.popup.closeDuration
        property font popupFont
        popupFont.family: theme.popup.font.family
        popupFont.pixelSize: 13
        property font popupSmallFont
        popupSmallFont.family: theme.popup.font.family
        popupSmallFont.pixelSize: 12
        property font popupTitleFont
        popupTitleFont.family: theme.popup.font.family
        popupTitleFont.pixelSize: 15
        popupTitleFont.weight: 600
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: lockKeysWidget.theme
    }

    readonly property string edge: bar.edge
    readonly property bool capsOn: Boolean(service?.capsLock)
    readonly property bool numOn: Boolean(service?.numLock)
    readonly property bool scrollOn: Boolean(service?.scrollLock)
    readonly property bool anyVisibleKey:
        (settings.showCapsLock && (!settings.hideWhenOff || capsOn))
        || (settings.showNumLock && (!settings.hideWhenOff || numOn))
        || (settings.showScrollLock && (!settings.hideWhenOff || scrollOn))

    readonly property string description: {
        const parts = []
        if (settings.showCapsLock)
            parts.push(qsTr("Caps: %1").arg(capsOn ? qsTr("On") : qsTr("Off")))
        if (settings.showNumLock)
            parts.push(qsTr("Num: %1").arg(numOn ? qsTr("On") : qsTr("Off")))
        if (settings.showScrollLock)
            parts.push(qsTr("Scroll: %1").arg(scrollOn ? qsTr("On") : qsTr("Off")))
        return parts.join(" | ") || qsTr("Lock Keys")
    }

    readonly property QtObject service: (lockKeysWidget.bar.context
        ? lockKeysWidget.bar.context.createService("LockKeysService", lockKeysWidget)
        : Environment.createService("LockKeysService", lockKeysWidget))

    Binding { target: lockKeysWidget.service; property: "active"; value: lockKeysWidget.visible; when: lockKeysWidget.service !== null }
    Binding { target: lockKeysWidget.service; property: "intervalMs"; value: lockKeysWidget.settings.intervalMs; when: lockKeysWidget.service !== null }

    function placePopup() {
        popup.place(lockKeysWidget, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
        } else {
            if (service)
                service.refresh()
            placePopup()
            popup.open()
        }
    }

    visible: !settings.hideWhenOff || anyVisibleKey
    implicitWidth: barRow.implicitWidth
    implicitHeight: barRow.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: description
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()
    Component.onDestruction: popup.hide()

    Hotkey {
        keys: lockKeysWidget.settings.hotkey
        onActivated: lockKeysWidget.togglePopup()
    }

    Connections {
        target: lockKeysWidget.Window.window
        function onVisibleChanged() {
            if (!lockKeysWidget.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) lockKeysWidget.placePopup() }
        function onYChanged() { if (popup.visible) lockKeysWidget.placePopup() }
    }

    Row {
        id: barRow
        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            visible: lockKeysWidget.bar.vertical
            text: lockKeysWidget.settings.icon
            textFormat: Text.PlainText
            color: (lockKeysWidget.capsOn || lockKeysWidget.numOn || lockKeysWidget.scrollOn)
                ? lockKeysWidget.settings.onColor
                : lockKeysWidget.settings.offColor
            font.family: lockKeysWidget.settings.iconFont.family
            font.weight: lockKeysWidget.settings.iconFont.weight
            font.variableAxes: lockKeysWidget.settings.iconFont.variableAxes
            font.pixelSize: lockKeysWidget.settings.iconSize

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: lockKeysWidget.togglePopup()
            }
        }

        Label {
            id: capsLabelItem
            objectName: "capsLabel"
            anchors.verticalCenter: parent.verticalCenter
            visible: !lockKeysWidget.bar.vertical && lockKeysWidget.settings.showCapsLock
                && (!lockKeysWidget.settings.hideWhenOff || lockKeysWidget.capsOn)
            text: lockKeysWidget.settings.capsLabel
            textFormat: Text.PlainText
            color: lockKeysWidget.capsOn ? lockKeysWidget.settings.onColor : lockKeysWidget.settings.offColor
            font: lockKeysWidget.settings.font

            MouseArea {
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                cursorShape: Qt.PointingHandCursor
                onClicked: mouse => {
                    if (mouse.button === Qt.RightButton)
                        lockKeysWidget.togglePopup()
                    else if (lockKeysWidget.service)
                        lockKeysWidget.service.toggleKey("caps")
                }
            }
        }

        Label {
            id: numLabelItem
            objectName: "numLabel"
            anchors.verticalCenter: parent.verticalCenter
            visible: !lockKeysWidget.bar.vertical && lockKeysWidget.settings.showNumLock
                && (!lockKeysWidget.settings.hideWhenOff || lockKeysWidget.numOn)
            text: lockKeysWidget.settings.numLabel
            textFormat: Text.PlainText
            color: lockKeysWidget.numOn ? lockKeysWidget.settings.onColor : lockKeysWidget.settings.offColor
            font: lockKeysWidget.settings.font

            MouseArea {
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                cursorShape: Qt.PointingHandCursor
                onClicked: mouse => {
                    if (mouse.button === Qt.RightButton)
                        lockKeysWidget.togglePopup()
                    else if (lockKeysWidget.service)
                        lockKeysWidget.service.toggleKey("num")
                }
            }
        }

        Label {
            id: scrollLabelItem
            objectName: "scrollLabel"
            anchors.verticalCenter: parent.verticalCenter
            visible: !lockKeysWidget.bar.vertical && lockKeysWidget.settings.showScrollLock
                && (!lockKeysWidget.settings.hideWhenOff || lockKeysWidget.scrollOn)
            text: lockKeysWidget.settings.scrollLabel
            textFormat: Text.PlainText
            color: lockKeysWidget.scrollOn ? lockKeysWidget.settings.onColor : lockKeysWidget.settings.offColor
            font: lockKeysWidget.settings.font

            MouseArea {
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                cursorShape: Qt.PointingHandCursor
                onClicked: mouse => {
                    if (mouse.button === Qt.RightButton)
                        lockKeysWidget.togglePopup()
                    else if (lockKeysWidget.service)
                        lockKeysWidget.service.toggleKey("scroll")
                }
            }
        }
    }

    HoverHandler {
        id: hoverHandler
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: lockKeysWidget.settings.tooltip && hoverHandler.hovered && !popup.visible
        delay: 400
        text: lockKeysWidget.description
        x: lockKeysWidget.edge === "left" ? lockKeysWidget.width + 6
            : lockKeysWidget.edge === "right" ? -implicitWidth - 6
            : (lockKeysWidget.width - implicitWidth) / 2
        y: lockKeysWidget.bar.vertical ? (lockKeysWidget.height - implicitHeight) / 2
            : lockKeysWidget.edge === "bottom" ? -implicitHeight - 6
            : lockKeysWidget.height + 6
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        objectName: "popup"
        title: qsTr("Lock Keys")
        anchor: lockKeysWidget
        font: lockKeysWidget.settings.popupFont
        theme: lockKeysWidget.theme
        backdropItem: panel
        width: Math.min(Math.max(200, lockKeysWidget.settings.popupWidth), lockKeysWidget.Screen.width - 32)
        height: popupContent.implicitHeight
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: lockKeysWidget.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: lockKeysWidget.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }
        onHeightChanged: { if (visible) lockKeysWidget.placePopup() }
        onWidthChanged: { if (visible) lockKeysWidget.placePopup() }

        Rectangle {
            id: panel
            anchors.fill: parent
            radius: lockKeysWidget.settings.popupRadius
            color: lockKeysWidget.settings.popupColor
            border.width: 1
            border.color: lockKeysWidget.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: lockKeysWidget.edge === "bottom" ? Item.Bottom
                : lockKeysWidget.edge === "left" ? Item.Left
                : lockKeysWidget.edge === "right" ? Item.Right : Item.Top

            ColumnLayout {
                id: popupContent
                width: parent.width
                spacing: 0

                Text {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.topMargin: 12
                    Layout.bottomMargin: 8
                    text: qsTr("Lock Keys")
                    textFormat: Text.PlainText
                    color: lockKeysWidget.settings.popupTextColor
                    font: lockKeysWidget.settings.popupTitleFont
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: lockKeysWidget.settings.popupDividerColor
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 12
                    Layout.topMargin: 8
                    Layout.bottomMargin: 6
                    visible: lockKeysWidget.settings.showCapsLock
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Caps Lock")
                        textFormat: Text.PlainText
                        color: lockKeysWidget.settings.popupTextColor
                        font: lockKeysWidget.settings.popupFont
                    }

                    Button {
                        text: lockKeysWidget.capsOn ? qsTr("On") : qsTr("Off")
                        highlighted: lockKeysWidget.capsOn
                        onClicked: if (lockKeysWidget.service) lockKeysWidget.service.toggleKey("caps")
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 12
                    Layout.topMargin: 6
                    Layout.bottomMargin: 6
                    visible: lockKeysWidget.settings.showNumLock
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Num Lock")
                        textFormat: Text.PlainText
                        color: lockKeysWidget.settings.popupTextColor
                        font: lockKeysWidget.settings.popupFont
                    }

                    Button {
                        text: lockKeysWidget.numOn ? qsTr("On") : qsTr("Off")
                        highlighted: lockKeysWidget.numOn
                        onClicked: if (lockKeysWidget.service) lockKeysWidget.service.toggleKey("num")
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 12
                    Layout.topMargin: 6
                    Layout.bottomMargin: 12
                    visible: lockKeysWidget.settings.showScrollLock
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Scroll Lock")
                        textFormat: Text.PlainText
                        color: lockKeysWidget.settings.popupTextColor
                        font: lockKeysWidget.settings.popupFont
                    }

                    Button {
                        text: lockKeysWidget.scrollOn ? qsTr("On") : qsTr("Off")
                        highlighted: lockKeysWidget.scrollOn
                        onClicked: if (lockKeysWidget.service) lockKeysWidget.service.toggleKey("scroll")
                    }
                }
            }
        }
    }
}
