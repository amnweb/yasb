pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: privacyWidget

    component Settings: QtObject {
        required property Theme theme

        property string cameraIcon: "\ue714"
        property string micIcon: "\ue720"
        property int iconSize: theme.bar.iconFont.pixelSize
        property bool hideWhenIdle: true
        property bool showAppNames: true
        property int intervalMs: 3000
        property bool tooltip: true
        property string hotkey: ""
        property int popupWidth: 280
        property string popupAlignment: "center"
        property int maxListHeight: 260
        property color cameraActiveColor: theme.colors.critical
        property color micActiveColor: theme.colors.warning
        property color inactiveColor: theme.colors.textTertiary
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
        theme: privacyWidget.theme
    }

    readonly property string edge: bar.edge
    readonly property bool camActive: Boolean(service?.cameraActive)
    readonly property bool micActive: Boolean(service?.micActive)
    readonly property var camApps: service?.cameraApps ?? []
    readonly property var micApps: service?.micApps ?? []
    readonly property bool anyActive: camActive || micActive

    readonly property var activeRows: {
        const rows = []
        for (let i = 0; i < camApps.length; i++)
            rows.push({ kind: "Camera", name: String(camApps[i]) })
        for (let j = 0; j < micApps.length; j++)
            rows.push({ kind: "Microphone", name: String(micApps[j]) })
        return rows
    }

    readonly property string barSummary: {
        if (!anyActive)
            return ""
        if (!settings.showAppNames)
            return ""
        const names = []
        if (camApps.length > 0)
            names.push(String(camApps[0]))
        else if (micApps.length > 0)
            names.push(String(micApps[0]))
        return names.join(", ")
    }

    readonly property string description: {
        if (!anyActive)
            return qsTr("Camera and microphone idle")
        const parts = []
        if (camActive)
            parts.push(qsTr("Camera: %1").arg(camApps.join(", ")))
        if (micActive)
            parts.push(qsTr("Mic: %1").arg(micApps.join(", ")))
        return parts.join(" | ")
    }

    readonly property QtObject service: (privacyWidget.bar.context
        ? privacyWidget.bar.context.createService("PrivacyService", privacyWidget)
        : Environment.createService("PrivacyService", privacyWidget))

    Binding { target: privacyWidget.service; property: "active"; value: privacyWidget.visible; when: privacyWidget.service !== null }
    Binding { target: privacyWidget.service; property: "intervalMs"; value: privacyWidget.settings.intervalMs; when: privacyWidget.service !== null }

    function placePopup() {
        popup.place(privacyWidget, edge, settings.popupGap, settings.popupAlignment)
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

    visible: !settings.hideWhenIdle || anyActive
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
        keys: privacyWidget.settings.hotkey
        onActivated: privacyWidget.togglePopup()
    }

    Connections {
        target: privacyWidget.Window.window
        function onVisibleChanged() {
            if (!privacyWidget.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) privacyWidget.placePopup() }
        function onYChanged() { if (popup.visible) privacyWidget.placePopup() }
    }

    Row {
        id: barRow
        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            objectName: "cameraIcon"
            anchors.verticalCenter: parent.verticalCenter
            visible: privacyWidget.camActive || !privacyWidget.settings.hideWhenIdle
            text: privacyWidget.settings.cameraIcon
            textFormat: Text.PlainText
            color: privacyWidget.camActive ? privacyWidget.settings.cameraActiveColor : privacyWidget.settings.inactiveColor
            font.family: privacyWidget.settings.iconFont.family
            font.weight: privacyWidget.settings.iconFont.weight
            font.variableAxes: privacyWidget.settings.iconFont.variableAxes
            font.pixelSize: privacyWidget.settings.iconSize
        }

        Text {
            objectName: "micIcon"
            anchors.verticalCenter: parent.verticalCenter
            visible: privacyWidget.micActive || !privacyWidget.settings.hideWhenIdle
            text: privacyWidget.settings.micIcon
            textFormat: Text.PlainText
            color: privacyWidget.micActive ? privacyWidget.settings.micActiveColor : privacyWidget.settings.inactiveColor
            font.family: privacyWidget.settings.iconFont.family
            font.weight: privacyWidget.settings.iconFont.weight
            font.variableAxes: privacyWidget.settings.iconFont.variableAxes
            font.pixelSize: privacyWidget.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: !privacyWidget.bar.vertical && privacyWidget.settings.showAppNames && privacyWidget.barSummary !== ""
            text: privacyWidget.barSummary
            textFormat: Text.PlainText
            color: privacyWidget.settings.textColor
            font: privacyWidget.settings.font
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: privacyWidget.togglePopup()
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: privacyWidget.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: privacyWidget.description
        x: privacyWidget.edge === "left" ? privacyWidget.width + 6
            : privacyWidget.edge === "right" ? -implicitWidth - 6
            : (privacyWidget.width - implicitWidth) / 2
        y: privacyWidget.bar.vertical ? (privacyWidget.height - implicitHeight) / 2
            : privacyWidget.edge === "bottom" ? -implicitHeight - 6
            : privacyWidget.height + 6
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        objectName: "popup"
        title: qsTr("Privacy Indicator")
        anchor: privacyWidget
        font: privacyWidget.settings.popupFont
        theme: privacyWidget.theme
        backdropItem: panel
        width: Math.min(Math.max(220, privacyWidget.settings.popupWidth), privacyWidget.Screen.width - 32)
        height: Math.min(popupContent.implicitHeight, privacyWidget.Screen.desktopAvailableHeight - 40)
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: privacyWidget.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: privacyWidget.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }
        onHeightChanged: { if (visible) privacyWidget.placePopup() }
        onWidthChanged: { if (visible) privacyWidget.placePopup() }

        Rectangle {
            id: panel
            anchors.fill: parent
            radius: privacyWidget.settings.popupRadius
            color: privacyWidget.settings.popupColor
            border.width: 1
            border.color: privacyWidget.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: privacyWidget.edge === "bottom" ? Item.Bottom
                : privacyWidget.edge === "left" ? Item.Left
                : privacyWidget.edge === "right" ? Item.Right : Item.Top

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
                        text: qsTr("Camera & Microphone")
                        textFormat: Text.PlainText
                        color: privacyWidget.settings.popupTextColor
                        font: privacyWidget.settings.popupTitleFont
                    }

                    Button {
                        text: qsTr("Refresh")
                        onClicked: if (privacyWidget.service) privacyWidget.service.refresh()
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: privacyWidget.settings.popupDividerColor
                }

                Text {
                    Layout.fillWidth: true
                    Layout.margins: 16
                    visible: appList.count === 0
                    text: qsTr("No apps currently using camera or microphone.")
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: privacyWidget.settings.popupSecondaryTextColor
                    font: privacyWidget.settings.popupSmallFont
                }

                ListView {
                    id: appList
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(contentHeight, privacyWidget.settings.maxListHeight)
                    visible: count > 0
                    clip: true
                    reuseItems: true
                    topMargin: 4
                    bottomMargin: 8
                    model: privacyWidget.activeRows
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}

                    delegate: Item {
                        id: appRow
                        required property var modelData
                        required property int index

                        width: appList.width
                        implicitHeight: rowLayout.implicitHeight + 12

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 16
                            anchors.rightMargin: 16
                            height: 1
                            visible: appRow.index > 0
                            color: privacyWidget.settings.popupDividerColor
                        }

                        RowLayout {
                            id: rowLayout
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 16
                            anchors.rightMargin: 16
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 8

                            Text {
                                text: appRow.modelData.kind === "Camera"
                                    ? privacyWidget.settings.cameraIcon
                                    : privacyWidget.settings.micIcon
                                textFormat: Text.PlainText
                                color: appRow.modelData.kind === "Camera"
                                    ? privacyWidget.settings.cameraActiveColor
                                    : privacyWidget.settings.micActiveColor
                                font.family: privacyWidget.settings.iconFont.family
                                font.weight: privacyWidget.settings.iconFont.weight
                                font.variableAxes: privacyWidget.settings.iconFont.variableAxes
                                font.pixelSize: 14
                            }

                            Column {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                spacing: 1

                                Text {
                                    width: parent.width
                                    text: appRow.modelData.name
                                    textFormat: Text.PlainText
                                    elide: Text.ElideRight
                                    color: privacyWidget.settings.popupTextColor
                                    font: privacyWidget.settings.popupFont
                                }

                                Text {
                                    width: parent.width
                                    text: appRow.modelData.kind
                                    textFormat: Text.PlainText
                                    color: privacyWidget.settings.popupSecondaryTextColor
                                    font: privacyWidget.settings.popupSmallFont
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
