pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: usbEjectWidget

    component Settings: QtObject {
        required property Theme theme

        property string icon: "\ue88e"
        property int iconSize: theme.bar.iconFont.pixelSize
        property bool hideWhenEmpty: true
        property bool showCountBadge: true
        property bool showFreeSpace: true
        property bool showDriveLetter: true
        property bool confirmBeforeEject: false
        property bool tooltip: true
        property string hotkey: ""
        property int popupWidth: 320
        property string popupAlignment: "center"
        property int maxListHeight: 300
        property color textColor: theme.colors.text
        property color accentColor: theme.colors.accent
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
        theme: usbEjectWidget.theme
    }

    readonly property string edge: bar.edge
    readonly property var driveList: service?.drives ?? []
    readonly property int driveCount: driveList.length
    readonly property string statusText: String(service?.status ?? "")
    readonly property string description: driveCount === 0
        ? qsTr("No removable drives")
        : qsTr("%n removable drive(s)", "", driveCount)

    readonly property QtObject service: (usbEjectWidget.bar.context
        ? usbEjectWidget.bar.context.createService("UsbEjectService", usbEjectWidget)
        : Environment.createService("UsbEjectService", usbEjectWidget))

    function formatBytes(bytes: real): string {
        if (!bytes || bytes <= 0)
            return "0 B"
        const units = ["B", "KB", "MB", "GB", "TB"]
        let value = bytes
        let idx = 0
        while (value >= 1024 && idx < units.length - 1) {
            value /= 1024
            idx++
        }
        return value.toFixed(value >= 10 || idx === 0 ? 0 : 1) + " " + units[idx]
    }

    function placePopup() {
        popup.place(usbEjectWidget, edge, settings.popupGap, settings.popupAlignment)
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

    visible: !settings.hideWhenEmpty || driveCount > 0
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
        keys: usbEjectWidget.settings.hotkey
        onActivated: usbEjectWidget.togglePopup()
    }

    Connections {
        target: usbEjectWidget.Window.window
        function onVisibleChanged() {
            if (!usbEjectWidget.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) usbEjectWidget.placePopup() }
        function onYChanged() { if (popup.visible) usbEjectWidget.placePopup() }
    }

    Row {
        id: barRow
        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            text: usbEjectWidget.settings.icon
            textFormat: Text.PlainText
            color: usbEjectWidget.driveCount > 0 ? usbEjectWidget.settings.accentColor : usbEjectWidget.settings.textColor
            font.family: usbEjectWidget.settings.iconFont.family
            font.weight: usbEjectWidget.settings.iconFont.weight
            font.variableAxes: usbEjectWidget.settings.iconFont.variableAxes
            font.pixelSize: usbEjectWidget.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: !usbEjectWidget.bar.vertical && usbEjectWidget.settings.showCountBadge && usbEjectWidget.driveCount > 0
            text: String(usbEjectWidget.driveCount)
            textFormat: Text.PlainText
            color: usbEjectWidget.settings.textColor
            font: usbEjectWidget.settings.font
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: usbEjectWidget.togglePopup()
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: usbEjectWidget.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: usbEjectWidget.description
        x: usbEjectWidget.edge === "left" ? usbEjectWidget.width + 6
            : usbEjectWidget.edge === "right" ? -implicitWidth - 6
            : (usbEjectWidget.width - implicitWidth) / 2
        y: usbEjectWidget.bar.vertical ? (usbEjectWidget.height - implicitHeight) / 2
            : usbEjectWidget.edge === "bottom" ? -implicitHeight - 6
            : usbEjectWidget.height + 6
    }

    BackdropPopup {
        id: popup

        property real reveal: 0
        property string pendingEject: ""

        objectName: "popup"
        title: qsTr("Removable Drives")
        anchor: usbEjectWidget
        font: usbEjectWidget.settings.popupFont
        theme: usbEjectWidget.theme
        backdropItem: panel
        width: Math.min(Math.max(240, usbEjectWidget.settings.popupWidth), usbEjectWidget.Screen.width - 32)
        height: Math.min(popupContent.implicitHeight, usbEjectWidget.Screen.desktopAvailableHeight - 40)
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: usbEjectWidget.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: usbEjectWidget.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible) {
                reveal = 0
                pendingEject = ""
            }
        }
        onHeightChanged: { if (visible) usbEjectWidget.placePopup() }
        onWidthChanged: { if (visible) usbEjectWidget.placePopup() }

        Rectangle {
            id: panel
            anchors.fill: parent
            radius: usbEjectWidget.settings.popupRadius
            color: usbEjectWidget.settings.popupColor
            border.width: 1
            border.color: usbEjectWidget.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: usbEjectWidget.edge === "bottom" ? Item.Bottom
                : usbEjectWidget.edge === "left" ? Item.Left
                : usbEjectWidget.edge === "right" ? Item.Right : Item.Top

            ColumnLayout {
                id: popupContent
                width: parent.width
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 12
                    Layout.topMargin: 12
                    Layout.bottomMargin: 8
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Removable Drives")
                        textFormat: Text.PlainText
                        color: usbEjectWidget.settings.popupTextColor
                        font: usbEjectWidget.settings.popupTitleFont
                    }

                    Button {
                        text: qsTr("Refresh")
                        onClicked: if (usbEjectWidget.service) usbEjectWidget.service.refresh()
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: usbEjectWidget.settings.popupDividerColor
                }

                Text {
                    Layout.fillWidth: true
                    Layout.margins: 16
                    visible: driveListView.count === 0
                    text: qsTr("No removable drives detected.")
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: usbEjectWidget.settings.popupSecondaryTextColor
                    font: usbEjectWidget.settings.popupSmallFont
                }

                ListView {
                    id: driveListView
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(contentHeight, usbEjectWidget.settings.maxListHeight)
                    visible: count > 0
                    clip: true
                    reuseItems: true
                    topMargin: 4
                    bottomMargin: 4
                    model: usbEjectWidget.driveList
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}

                    delegate: Item {
                        id: driveRow
                        required property var modelData
                        required property int index

                        width: driveListView.width
                        implicitHeight: rowLayout.implicitHeight + 14

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 16
                            anchors.rightMargin: 16
                            height: 1
                            visible: driveRow.index > 0
                            color: usbEjectWidget.settings.popupDividerColor
                        }

                        RowLayout {
                            id: rowLayout
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 16
                            anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 8

                            Column {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                spacing: 2

                                Text {
                                    width: parent.width
                                    text: {
                                        const label = driveRow.modelData?.label ?? ""
                                        const letter = driveRow.modelData?.letter ?? ""
                                        return usbEjectWidget.settings.showDriveLetter && letter !== ""
                                            ? label + " (" + letter + ")"
                                            : label
                                    }
                                    textFormat: Text.PlainText
                                    elide: Text.ElideRight
                                    color: usbEjectWidget.settings.popupTextColor
                                    font: usbEjectWidget.settings.popupFont
                                }

                                Text {
                                    width: parent.width
                                    visible: usbEjectWidget.settings.showFreeSpace
                                    text: qsTr("%1 free of %2").arg(
                                        usbEjectWidget.formatBytes(driveRow.modelData?.freeBytes ?? 0),
                                        usbEjectWidget.formatBytes(driveRow.modelData?.totalBytes ?? 0)
                                    )
                                    textFormat: Text.PlainText
                                    color: usbEjectWidget.settings.popupSecondaryTextColor
                                    font: usbEjectWidget.settings.popupSmallFont
                                }
                            }

                            Button {
                                visible: popup.pendingEject === (driveRow.modelData?.letter ?? "")
                                text: qsTr("Cancel")
                                onClicked: popup.pendingEject = ""
                            }

                            Button {
                                readonly property string letter: driveRow.modelData?.letter ?? ""
                                text: popup.pendingEject === letter ? qsTr("Confirm") : qsTr("Eject")
                                highlighted: popup.pendingEject === letter
                                onClicked: {
                                    if (!usbEjectWidget.service || letter === "")
                                        return
                                    if (usbEjectWidget.settings.confirmBeforeEject && popup.pendingEject !== letter) {
                                        popup.pendingEject = letter
                                    } else {
                                        popup.pendingEject = ""
                                        usbEjectWidget.service.eject(letter)
                                    }
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    visible: usbEjectWidget.statusText !== ""
                    color: usbEjectWidget.settings.popupDividerColor
                }

                Text {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.topMargin: 8
                    Layout.bottomMargin: 10
                    visible: usbEjectWidget.statusText !== ""
                    text: usbEjectWidget.statusText
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: usbEjectWidget.settings.popupSecondaryTextColor
                    font: usbEjectWidget.settings.popupSmallFont
                }
            }
        }
    }
}
