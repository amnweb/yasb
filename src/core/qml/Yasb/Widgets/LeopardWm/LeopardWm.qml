pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: leopardWm

    component Settings: QtObject {
        required property Theme theme

        property string icon: "\ue737"
        property string cliPath: "leopardwm-cli"
        property bool showEmptyWorkspaces: false
        property bool showLayoutLabel: true
        property bool scrollToSwitch: true
        property int workspaceGap: 6
        property bool tooltip: true

        property color textColor: theme.colors.text
        property color focusedColor: theme.colors.accent
        property color focusedTextColor: theme.colors.textOnAccent
        property color occupiedColor: theme.colors.text
        property color emptyColor: theme.colors.textTertiary
        property font font
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
        property int iconSize: theme.bar.iconFont.pixelSize

        property int popupWidth: 260
        property string popupAlignment: "center"
        property color popupColor: theme.popup.background
        property color popupBorderColor: theme.popup.border
        property color popupTextColor: theme.colors.text
        property color popupSecondaryTextColor: theme.colors.textSecondary
        property color popupTertiaryTextColor: theme.colors.textTertiary
        property color popupDividerColor: theme.colors.divider
        property color popupControlColor: theme.colors.control
        property color popupControlHoverColor: theme.colors.controlHover
        property color popupControlBorderColor: theme.colors.controlBorder
        property real popupRadius: theme.popup.radius
        property real popupGap: theme.popup.gap
        property int popupOpenDuration: theme.popup.openDuration
        property int popupCloseDuration: theme.popup.closeDuration
        property font popupFont
        popupFont.family: theme.popup.font.family
        popupFont.pixelSize: 13
        property font popupSmallFont
        popupSmallFont.family: theme.popup.font.family
        popupSmallFont.pixelSize: 11
        property font popupTitleFont
        popupTitleFont.family: theme.popup.font.family
        popupTitleFont.pixelSize: 15
        popupTitleFont.weight: 600
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: leopardWm.theme
    }

    readonly property string edge: bar.edge
    readonly property QtObject service: leopardWm.bar.context
        ? leopardWm.bar.context.createService("LeopardWmService", leopardWm)
        : Environment.createService("LeopardWmService", leopardWm)

    readonly property var visibleWorkspaces: {
        const list = service.workspaces || []
        if (settings.showEmptyWorkspaces)
            return list
        const filtered = []
        for (let i = 0; i < list.length; i++) {
            const ws = list[i]
            if (ws && (ws.focused || ws.occupied))
                filtered.push(ws)
        }
        return filtered
    }

    function stepWorkspace(delta: int) {
        const list = service.workspaces || []
        if (list.length === 0)
            return
        let current = 0
        for (let i = 0; i < list.length; i++) {
            if (list[i]?.focused) {
                current = i
                break
            }
        }
        const next = (current + delta + list.length) % list.length
        const target = list[next]
        if (target)
            service.focusWorkspace(Number(target.index))
    }

    function placePopup() {
        popup.place(leopardWm, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
        } else {
            service.refresh()
            placePopup()
            popup.open()
        }
    }

    implicitWidth: barRow.implicitWidth
    implicitHeight: barRow.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("LeopardWM · %1").arg(service.activeLayout || qsTr("Disconnected"))
    Accessible.onPressAction: togglePopup()

    Component.onDestruction: popup.hide()

    Binding { target: leopardWm.service; property: "objectName"; value: "service" }
    Binding { target: leopardWm.service; property: "cliPath"; value: leopardWm.settings.cliPath }
    Binding {
        target: leopardWm.service
        property: "active"
        value: leopardWm.Window.window ? leopardWm.Window.window.visible : true
    }

    Connections {
        target: leopardWm.Window.window
        function onVisibleChanged() {
            if (!leopardWm.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) leopardWm.placePopup() }
        function onYChanged() { if (popup.visible) leopardWm.placePopup() }
    }

    Connections {
        target: popup
        function onHeightChanged() { if (popup.visible) leopardWm.placePopup() }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.NoButton
        onWheel: wheel => {
            if (!leopardWm.settings.scrollToSwitch)
                return
            if (wheel.angleDelta.y > 0)
                leopardWm.stepWorkspace(-1)
            else if (wheel.angleDelta.y < 0)
                leopardWm.stepWorkspace(1)
            wheel.accepted = true
        }
    }

    Row {
        id: barRow

        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: leopardWm.settings.workspaceGap

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: leopardWm.settings.icon
            textFormat: Text.PlainText
            color: leopardWm.service.connected ? leopardWm.settings.textColor : leopardWm.settings.emptyColor
            font.family: leopardWm.settings.iconFont.family
            font.weight: leopardWm.settings.iconFont.weight
            font.variableAxes: leopardWm.settings.iconFont.variableAxes
            font.pixelSize: leopardWm.settings.iconSize

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: leopardWm.togglePopup()
            }
        }

        Repeater {
            model: leopardWm.bar.vertical ? [] : leopardWm.visibleWorkspaces

            delegate: Rectangle {
                id: pill

                required property var modelData

                readonly property bool isFocused: Boolean(modelData?.focused)
                readonly property bool isOccupied: Boolean(modelData?.occupied)

                anchors.verticalCenter: parent.verticalCenter
                implicitWidth: Math.max(20, pillLabel.implicitWidth + 12)
                implicitHeight: Math.min(22, barRow.height - 2)
                radius: 4
                color: isFocused ? leopardWm.settings.focusedColor : "transparent"

                Label {
                    id: pillLabel

                    anchors.centerIn: parent
                    text: String(pill.modelData?.name || pill.modelData?.index || "")
                    textFormat: Text.PlainText
                    color: pill.isFocused
                        ? leopardWm.settings.focusedTextColor
                        : pill.isOccupied ? leopardWm.settings.occupiedColor : leopardWm.settings.emptyColor
                    font: leopardWm.settings.font
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: leopardWm.service.focusWorkspace(Number(pill.modelData?.index || 0))
                }
            }
        }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            visible: !leopardWm.bar.vertical && leopardWm.settings.showLayoutLabel && leopardWm.service.activeLayout !== ""
            implicitWidth: layoutLabel.implicitWidth + 10
            implicitHeight: Math.min(22, barRow.height - 2)
            radius: 4
            color: layoutArea.containsMouse ? leopardWm.settings.popupControlHoverColor : leopardWm.settings.popupControlColor
            border.width: 1
            border.color: leopardWm.settings.popupControlBorderColor

            Label {
                id: layoutLabel

                anchors.centerIn: parent
                text: leopardWm.service.activeLayout
                textFormat: Text.PlainText
                color: leopardWm.settings.textColor
                font: leopardWm.settings.font
            }

            MouseArea {
                id: layoutArea

                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: leopardWm.service.cycleLayout()
            }
        }
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        title: "LeopardWM"
        width: leopardWm.settings.popupWidth
        height: popupContent.implicitHeight
        anchor: leopardWm
        font: leopardWm.settings.popupFont
        theme: leopardWm.theme
        backdropItem: surface
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: leopardWm.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: leopardWm.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }

        Rectangle {
            id: surface

            anchors.fill: parent
            radius: leopardWm.settings.popupRadius
            color: leopardWm.settings.popupColor
            border.width: 1
            border.color: leopardWm.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.9 + popup.reveal * 0.1
            transformOrigin: leopardWm.edge === "bottom" ? Item.Bottom
                : leopardWm.edge === "left" ? Item.Left
                : leopardWm.edge === "right" ? Item.Right : Item.Top

            ColumnLayout {
                id: popupContent

                width: parent.width
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 14
                    Layout.topMargin: 12
                    Layout.bottomMargin: 10

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("LeopardWM")
                        textFormat: Text.PlainText
                        color: leopardWm.settings.popupTextColor
                        font: leopardWm.settings.popupTitleFont
                    }

                    Button {
                        text: qsTr("Cycle Layout")
                        leftPadding: 8
                        rightPadding: 8
                        topPadding: 4
                        bottomPadding: 4
                        font: leopardWm.settings.popupSmallFont
                        onClicked: leopardWm.service.cycleLayout()
                        background: Rectangle {
                            radius: 4
                            color: parent.hovered ? leopardWm.settings.popupControlHoverColor : leopardWm.settings.popupControlColor
                            border.width: 1
                            border.color: leopardWm.settings.popupControlBorderColor
                        }
                        contentItem: Text {
                            text: parent.text
                            textFormat: Text.PlainText
                            font: parent.font
                            color: leopardWm.settings.popupTextColor
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: leopardWm.settings.popupDividerColor
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: 14
                    spacing: 6

                    Text {
                        text: leopardWm.service.connected
                            ? qsTr("Layout: %1").arg(leopardWm.service.activeLayout || qsTr("Default"))
                            : qsTr("LeopardWM is not running")
                        textFormat: Text.PlainText
                        color: leopardWm.service.connected ? leopardWm.settings.popupTextColor : leopardWm.settings.popupTertiaryTextColor
                        font: leopardWm.settings.popupFont
                    }

                    Text {
                        text: qsTr("%1 workspaces").arg(leopardWm.service.workspaces.length)
                        textFormat: Text.PlainText
                        color: leopardWm.settings.popupSecondaryTextColor
                        font: leopardWm.settings.popupSmallFont
                    }
                }
            }
        }
    }
}
