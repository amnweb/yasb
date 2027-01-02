pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: libreMonitor

    component Settings: QtObject {
        required property Theme theme

        property string url: "http://localhost:8085"
        property string sensorId: "/amdcpu/0/load/0"
        property int updateInterval: 2000
        property real timeout: 3.0
        property string username: ""
        property string password: ""
        property int historySize: 60
        property int precision: 1
        // Placeholders: {value}, {unit}, {min}, {max}, {status}
        property string label: "{value}{unit}"
        property string alternateLabel: "{value} ({min}/{max}) {unit}"
        property string icon: "\ue9d9"
        property int iconSize: theme.bar.iconFont.pixelSize
        property bool tooltip: true
        property int popupWidth: 320
        property string popupAlignment: "center"
        property color graphColor: theme.colors.accent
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
        property color popupTertiaryTextColor: theme.colors.textTertiary
        property color popupCardColor: theme.colors.card
        property color popupCardBorderColor: theme.colors.cardBorder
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
        popupTitleFont.pixelSize: 16
        popupTitleFont.weight: 600
        property font valueFont
        valueFont.family: theme.popup.font.family
        valueFont.pixelSize: 22
        valueFont.weight: 700
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: libreMonitor.theme
    }

    property bool showAlternate: false
    readonly property bool dark: theme.dark
    readonly property string edge: bar.edge
    readonly property int precision: Math.max(0, Math.min(20, settings.precision))
    readonly property string text: format(showAlternate ? settings.alternateLabel : settings.label)

    function format(template: string): string {
        if (!monitor.connected)
            return monitor.status
        const p = precision
        const values = {
            value: monitor.value.toFixed(p),
            unit: monitor.unit,
            min: monitor.minValue.toFixed(p),
            max: monitor.maxValue.toFixed(p),
            status: monitor.status
        }
        return template.replace(/\{(\w+)\}/g, (match, key) => values[key] ?? match)
    }

    function placePopup() {
        popup.place(libreMonitor, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
        } else {
            placePopup()
            popup.open()
        }
    }

    implicitWidth: barRow.implicitWidth
    implicitHeight: barRow.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: monitor.connected ? `${monitor.value.toFixed(precision)} ${monitor.unit}` : monitor.status
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()

    Component.onDestruction: popup.hide()

    readonly property QtObject monitor: libreMonitor.bar.context.createService("LibreHardwareMonitor", libreMonitor)
    Binding { target: libreMonitor.monitor; property: "url"; value: libreMonitor.settings.url }
    Binding { target: libreMonitor.monitor; property: "sensorId"; value: libreMonitor.settings.sensorId }
    Binding { target: libreMonitor.monitor; property: "updateInterval"; value: libreMonitor.settings.updateInterval }
    Binding { target: libreMonitor.monitor; property: "timeout"; value: libreMonitor.settings.timeout }
    Binding { target: libreMonitor.monitor; property: "username"; value: libreMonitor.settings.username }
    Binding { target: libreMonitor.monitor; property: "password"; value: libreMonitor.settings.password }
    Binding { target: libreMonitor.monitor; property: "historySize"; value: libreMonitor.settings.historySize }

    Connections {
        target: libreMonitor.Window.window
        function onVisibleChanged() {
            if (!libreMonitor.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) libreMonitor.placePopup() }
        function onYChanged() { if (popup.visible) libreMonitor.placePopup() }
    }

    Row {
        id: barRow
        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            visible: libreMonitor.settings.icon !== ""
            text: libreMonitor.settings.icon
            textFormat: Text.PlainText
            color: libreMonitor.settings.textColor
            font.family: libreMonitor.settings.iconFont.family
            font.weight: libreMonitor.settings.iconFont.weight
            font.variableAxes: libreMonitor.settings.iconFont.variableAxes
            font.pixelSize: libreMonitor.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && (!libreMonitor.bar.vertical || libreMonitor.settings.icon === "")
            text: libreMonitor.text
            textFormat: Text.PlainText
            color: libreMonitor.settings.textColor
            font: libreMonitor.settings.font
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        onClicked: event => {
            if (event.button === Qt.LeftButton)
                libreMonitor.togglePopup()
            else
                libreMonitor.showAlternate = !libreMonitor.showAlternate
        }
    }

    ToolTip {
        popupType: Popup.Window
        visible: libreMonitor.settings.tooltip && mouse.containsMouse && !popup.visible
        delay: 400
        text: visible
            ? (monitor.connected
                ? qsTr("Sensor: %1\nCurrent: %2 %3\nMin: %4 · Max: %5")
                    .arg(libreMonitor.settings.sensorId)
                    .arg(monitor.value.toFixed(libreMonitor.precision))
                    .arg(monitor.unit)
                    .arg(monitor.minValue.toFixed(libreMonitor.precision))
                    .arg(monitor.maxValue.toFixed(libreMonitor.precision))
                : (monitor.error || monitor.status))
            : ""
        x: libreMonitor.edge === "left" ? libreMonitor.width + 6 : libreMonitor.edge === "right" ? -implicitWidth - 6 : (libreMonitor.width - implicitWidth) / 2
        y: libreMonitor.bar.vertical ? (libreMonitor.height - implicitHeight) / 2 : libreMonitor.edge === "bottom" ? -implicitHeight - 6 : libreMonitor.height + 6
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        objectName: "menu"
        title: qsTr("LibreHardwareMonitor")
        anchor: libreMonitor
        font: libreMonitor.settings.popupFont
        theme: libreMonitor.theme
        backdropItem: panel
        width: libreMonitor.settings.popupWidth
        height: contentCol.implicitHeight
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: libreMonitor.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: libreMonitor.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: { if (!visible) reveal = 0 }

        Rectangle {
            id: panel
            anchors.fill: parent
            radius: libreMonitor.settings.popupRadius
            color: libreMonitor.settings.popupColor
            border.width: 1
            border.color: libreMonitor.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            clip: true

            ColumnLayout {
                id: contentCol
                width: parent.width
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 16
                    spacing: 8

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Label {
                            text: qsTr("Hardware Sensor")
                            font: libreMonitor.settings.popupTitleFont
                            color: libreMonitor.settings.popupTextColor
                        }
                        Label {
                            text: libreMonitor.settings.sensorId || libreMonitor.settings.url
                            font: libreMonitor.settings.popupSmallFont
                            color: libreMonitor.settings.popupSecondaryTextColor
                            elide: Text.ElideMiddle
                            Layout.fillWidth: true
                        }
                    }

                    Button {
                        text: qsTr("Refresh")
                        onClicked: monitor.refresh()
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: libreMonitor.settings.popupDividerColor
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: 16
                    spacing: 12

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: statRow.implicitHeight + 24
                        radius: 8
                        color: libreMonitor.settings.popupCardColor
                        border.width: 1
                        border.color: libreMonitor.settings.popupCardBorderColor

                        RowLayout {
                            id: statRow
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 12

                            Label {
                                Layout.fillWidth: true
                                text: monitor.connected
                                    ? `${monitor.value.toFixed(libreMonitor.precision)} ${monitor.unit}`.trim()
                                    : monitor.status
                                font: libreMonitor.settings.valueFont
                                color: libreMonitor.settings.popupTextColor
                            }

                            ColumnLayout {
                                spacing: 2
                                Label {
                                    text: qsTr("Min: %1").arg(monitor.minValue.toFixed(libreMonitor.precision))
                                    font: libreMonitor.settings.popupSmallFont
                                    color: libreMonitor.settings.popupSecondaryTextColor
                                }
                                Label {
                                    text: qsTr("Max: %1").arg(monitor.maxValue.toFixed(libreMonitor.precision))
                                    font: libreMonitor.settings.popupSmallFont
                                    color: libreMonitor.settings.popupSecondaryTextColor
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 64
                        radius: 8
                        color: libreMonitor.settings.popupCardColor
                        border.width: 1
                        border.color: libreMonitor.settings.popupCardBorderColor
                        visible: monitor.historyCount > 0

                        Row {
                            id: historyRow
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 2

                            Repeater {
                                model: popup.visible ? monitor.history.slice(-24) : []

                                delegate: Rectangle {
                                    required property real modelData
                                    readonly property real span: Math.max(0.0001, monitor.maxValue - monitor.minValue)
                                    readonly property real ratio: monitor.maxValue === monitor.minValue
                                        ? 0.5 : Math.max(0.08, Math.min(1.0, (modelData - monitor.minValue) / span))
                                    width: Math.max(4, Math.floor((historyRow.width - 23 * 2) / 24))
                                    height: Math.round(historyRow.height * ratio)
                                    y: historyRow.height - height
                                    radius: 2
                                    color: libreMonitor.settings.graphColor
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
