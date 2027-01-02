pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: mobileData

    component Settings: QtObject {
        required property Theme theme

        property string icon: "\uec3b"
        property bool hideWhenNoModem: true
        property bool showCarrier: false
        property bool showGeneration: true
        property bool showSignalBars: true
        property int intervalMs: 5000
        property bool tooltip: true

        property color textColor: theme.colors.text
        property color activeColor: theme.colors.success
        property color disconnectedColor: theme.colors.textTertiary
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
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: mobileData.theme
    }

    readonly property string edge: bar.edge
    readonly property QtObject service: mobileData.bar.context
        ? mobileData.bar.context.createService("MobileDataService", mobileData)
        : Environment.createService("MobileDataService", mobileData)

    readonly property string generationLabel: {
        const raw = String(service.networkType || "").trim()
        if (!raw)
            return service.connected ? "LTE" : ""
        if (raw.indexOf("5G") >= 0)
            return "5G"
        if (raw.indexOf("LTE") >= 0)
            return "LTE"
        if (raw.indexOf("4G") >= 0)
            return "4G"
        if (raw.indexOf("3G") >= 0 || raw.indexOf("HSPA") >= 0 || raw.indexOf("UMTS") >= 0)
            return "3G"
        return raw
    }

    readonly property int signalLevel: {
        const sig = Number(service.signal || 0)
        if (!service.connected || sig <= 0)
            return 0
        if (sig >= 75)
            return 4
        if (sig >= 50)
            return 3
        if (sig >= 25)
            return 2
        return 1
    }

    readonly property string barLabelText: {
        const parts = []
        if (settings.showCarrier && service.carrier)
            parts.push(service.carrier)
        if (settings.showGeneration && generationLabel)
            parts.push(generationLabel)
        return parts.join(" ")
    }

    function placePopup() {
        popup.place(mobileData, edge, settings.popupGap, settings.popupAlignment)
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

    visible: !settings.hideWhenNoModem || service.modemPresent
    implicitWidth: visible ? barRow.implicitWidth : 0
    implicitHeight: visible ? barRow.implicitHeight : 0
    activeFocusOnTab: visible
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Mobile Data: %1").arg(service.connected ? (service.carrier || generationLabel) : qsTr("Disconnected"))
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()

    Component.onDestruction: popup.hide()

    Binding { target: mobileData.service; property: "objectName"; value: "service" }
    Binding { target: mobileData.service; property: "intervalMs"; value: mobileData.settings.intervalMs }
    Binding {
        target: mobileData.service
        property: "active"
        value: mobileData.visible && (mobileData.Window.window ? mobileData.Window.window.visible : true)
    }

    Connections {
        target: mobileData.Window.window
        function onVisibleChanged() {
            if (!mobileData.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) mobileData.placePopup() }
        function onYChanged() { if (popup.visible) mobileData.placePopup() }
    }

    Connections {
        target: popup
        function onHeightChanged() { if (popup.visible) mobileData.placePopup() }
    }

    Row {
        id: barRow

        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 5

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: mobileData.settings.icon
            textFormat: Text.PlainText
            color: mobileData.service.connected ? mobileData.settings.activeColor : mobileData.settings.disconnectedColor
            font.family: mobileData.settings.iconFont.family
            font.weight: mobileData.settings.iconFont.weight
            font.variableAxes: mobileData.settings.iconFont.variableAxes
            font.pixelSize: mobileData.settings.iconSize
        }

        Row {
            anchors.verticalCenter: parent.verticalCenter
            visible: mobileData.settings.showSignalBars && !mobileData.bar.vertical
            spacing: 2

            Repeater {
                model: 4

                delegate: Rectangle {
                    required property int index

                    width: 3
                    height: 4 + index * 2
                    radius: 1
                    anchors.bottom: parent.bottom
                    color: index < mobileData.signalLevel
                        ? mobileData.settings.activeColor
                        : mobileData.settings.disconnectedColor
                }
            }
        }

        Label {
            anchors.verticalCenter: parent.verticalCenter
            visible: !mobileData.bar.vertical && mobileData.barLabelText !== ""
            text: mobileData.barLabelText
            textFormat: Text.PlainText
            color: mobileData.service.connected ? mobileData.settings.textColor : mobileData.settings.disconnectedColor
            font: mobileData.settings.font
        }
    }

    MouseArea {
        id: area

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: mobileData.togglePopup()
    }

    ToolTip {
        popupType: Popup.Window
        visible: mobileData.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: mobileData.service.modemPresent
            ? qsTr("%1 · %2%").arg(mobileData.service.carrier || (mobileData.service.connected ? qsTr("Connected") : qsTr("Disconnected"))).arg(mobileData.service.signal)
            : qsTr("No cellular modem detected")
        x: mobileData.edge === "left" ? mobileData.width + mobileData.settings.popupGap
            : mobileData.edge === "right" ? -implicitWidth - mobileData.settings.popupGap : (mobileData.width - implicitWidth) / 2
        y: mobileData.bar.vertical ? (mobileData.height - implicitHeight) / 2
            : mobileData.edge === "bottom" ? -implicitHeight - mobileData.settings.popupGap : mobileData.height + mobileData.settings.popupGap
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        title: "Mobile Data"
        width: mobileData.settings.popupWidth
        height: popupContent.implicitHeight
        anchor: mobileData
        font: mobileData.settings.popupFont
        theme: mobileData.theme
        backdropItem: surface
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: mobileData.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: mobileData.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }

        Rectangle {
            id: surface

            anchors.fill: parent
            radius: mobileData.settings.popupRadius
            color: mobileData.settings.popupColor
            border.width: 1
            border.color: mobileData.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.9 + popup.reveal * 0.1
            transformOrigin: mobileData.edge === "bottom" ? Item.Bottom
                : mobileData.edge === "left" ? Item.Left
                : mobileData.edge === "right" ? Item.Right : Item.Top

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
                        text: qsTr("Mobile Data")
                        textFormat: Text.PlainText
                        color: mobileData.settings.popupTextColor
                        font: mobileData.settings.popupTitleFont
                    }

                    Button {
                        text: qsTr("Refresh")
                        leftPadding: 8
                        rightPadding: 8
                        topPadding: 4
                        bottomPadding: 4
                        font: mobileData.settings.popupSmallFont
                        onClicked: mobileData.service.refresh()
                        background: Rectangle {
                            radius: 4
                            color: parent.hovered ? mobileData.settings.popupControlHoverColor : mobileData.settings.popupControlColor
                            border.width: 1
                            border.color: mobileData.settings.popupControlBorderColor
                        }
                        contentItem: Text {
                            text: parent.text
                            textFormat: Text.PlainText
                            font: parent.font
                            color: mobileData.settings.popupTextColor
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: mobileData.settings.popupDividerColor
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: 16
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("Status")
                            textFormat: Text.PlainText
                            color: mobileData.settings.popupSecondaryTextColor
                            font: mobileData.settings.popupFont
                        }
                        Text {
                            text: !mobileData.service.modemPresent
                                ? qsTr("No modem")
                                : mobileData.service.connected ? qsTr("Connected") : qsTr("Disconnected")
                            textFormat: Text.PlainText
                            color: mobileData.service.connected ? mobileData.settings.activeColor : mobileData.settings.popupTextColor
                            font: mobileData.settings.popupFont
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: mobileData.service.modemPresent
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("Carrier")
                            textFormat: Text.PlainText
                            color: mobileData.settings.popupSecondaryTextColor
                            font: mobileData.settings.popupFont
                        }
                        Text {
                            text: mobileData.service.carrier || qsTr("Unknown")
                            textFormat: Text.PlainText
                            color: mobileData.settings.popupTextColor
                            font: mobileData.settings.popupFont
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: mobileData.service.modemPresent
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("Network")
                            textFormat: Text.PlainText
                            color: mobileData.settings.popupSecondaryTextColor
                            font: mobileData.settings.popupFont
                        }
                        Text {
                            text: mobileData.service.networkType || mobileData.generationLabel || qsTr("Unknown")
                            textFormat: Text.PlainText
                            color: mobileData.settings.popupTextColor
                            font: mobileData.settings.popupFont
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: mobileData.service.modemPresent
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("Signal")
                            textFormat: Text.PlainText
                            color: mobileData.settings.popupSecondaryTextColor
                            font: mobileData.settings.popupFont
                        }
                        Text {
                            text: qsTr("%1%").arg(mobileData.service.signal)
                            textFormat: Text.PlainText
                            color: mobileData.settings.popupTextColor
                            font: mobileData.settings.popupFont
                        }
                    }
                }
            }
        }
    }
}
