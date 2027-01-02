pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: caffeineWidget

    component Settings: QtObject {
        required property Theme theme

        property string iconOn: "\uec32"
        property string iconOff: "\ue708"
        property int iconSize: theme.bar.iconFont.pixelSize
        property bool keepDisplayOn: true
        property int autoDisableMinutes: 0
        property bool showRemainingTime: true
        property list<int> presets: [15, 30, 60, 120]
        property bool tooltip: true
        property string hotkey: ""
        property int popupWidth: 260
        property string popupAlignment: "center"
        property color activeColor: theme.colors.accent
        property color inactiveColor: theme.colors.textSecondary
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
        theme: caffeineWidget.theme
    }

    readonly property string edge: bar.edge
    readonly property bool isAwake: Boolean(service?.awake)
    readonly property int remainingSeconds: Number(service?.remainingSeconds ?? 0)
    readonly property string remainingText: {
        if (!isAwake || remainingSeconds <= 0)
            return ""
        const mins = Math.floor(remainingSeconds / 60)
        const secs = remainingSeconds % 60
        return mins + ":" + (secs < 10 ? "0" : "") + secs
    }
    readonly property string description: {
        if (!isAwake)
            return qsTr("Caffeine off")
        if (remainingText !== "")
            return qsTr("Keeping awake (%1 left)").arg(remainingText)
        return qsTr("Keeping awake")
    }

    readonly property QtObject service: (caffeineWidget.bar.context
        ? caffeineWidget.bar.context.createService("CaffeineService", caffeineWidget)
        : Environment.createService("CaffeineService", caffeineWidget))

    Binding { target: caffeineWidget.service; property: "keepDisplayOn"; value: caffeineWidget.settings.keepDisplayOn; when: caffeineWidget.service !== null }

    Component.onCompleted: {
        if (service && settings.autoDisableMinutes > 0)
            service.autoDisableMinutes = settings.autoDisableMinutes
    }

    function placePopup() {
        popup.place(caffeineWidget, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
        } else {
            placePopup()
            popup.open()
        }
    }

    function startPreset(minutes: int) {
        if (!service)
            return
        service.autoDisableMinutes = Math.max(0, minutes)
        service.setAwake(true)
    }

    implicitWidth: barRow.implicitWidth
    implicitHeight: barRow.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: description
    Accessible.onPressAction: if (service) service.toggle()
    Keys.onReturnPressed: if (service) service.toggle()
    Keys.onSpacePressed: togglePopup()
    Component.onDestruction: popup.hide()

    Hotkey {
        keys: caffeineWidget.settings.hotkey
        onActivated: if (caffeineWidget.service) caffeineWidget.service.toggle()
    }

    Connections {
        target: caffeineWidget.Window.window
        function onVisibleChanged() {
            if (!caffeineWidget.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) caffeineWidget.placePopup() }
        function onYChanged() { if (popup.visible) caffeineWidget.placePopup() }
    }

    Row {
        id: barRow
        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            text: caffeineWidget.isAwake ? caffeineWidget.settings.iconOn : caffeineWidget.settings.iconOff
            textFormat: Text.PlainText
            color: caffeineWidget.isAwake ? caffeineWidget.settings.activeColor : caffeineWidget.settings.inactiveColor
            font.family: caffeineWidget.settings.iconFont.family
            font.weight: caffeineWidget.settings.iconFont.weight
            font.variableAxes: caffeineWidget.settings.iconFont.variableAxes
            font.pixelSize: caffeineWidget.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: !caffeineWidget.bar.vertical && caffeineWidget.settings.showRemainingTime && caffeineWidget.remainingText !== ""
            text: caffeineWidget.remainingText
            textFormat: Text.PlainText
            color: caffeineWidget.settings.activeColor
            font: caffeineWidget.settings.font
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        onClicked: mouse => {
            if (mouse.button === Qt.RightButton)
                caffeineWidget.togglePopup()
            else if (caffeineWidget.service)
                caffeineWidget.service.toggle()
        }
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: caffeineWidget.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: caffeineWidget.description
        x: caffeineWidget.edge === "left" ? caffeineWidget.width + 6
            : caffeineWidget.edge === "right" ? -implicitWidth - 6
            : (caffeineWidget.width - implicitWidth) / 2
        y: caffeineWidget.bar.vertical ? (caffeineWidget.height - implicitHeight) / 2
            : caffeineWidget.edge === "bottom" ? -implicitHeight - 6
            : caffeineWidget.height + 6
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        objectName: "popup"
        title: qsTr("Caffeine")
        anchor: caffeineWidget
        font: caffeineWidget.settings.popupFont
        theme: caffeineWidget.theme
        backdropItem: panel
        width: Math.min(Math.max(220, caffeineWidget.settings.popupWidth), caffeineWidget.Screen.width - 32)
        height: popupContent.implicitHeight
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: caffeineWidget.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: caffeineWidget.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }
        onHeightChanged: { if (visible) caffeineWidget.placePopup() }
        onWidthChanged: { if (visible) caffeineWidget.placePopup() }

        Rectangle {
            id: panel
            anchors.fill: parent
            radius: caffeineWidget.settings.popupRadius
            color: caffeineWidget.settings.popupColor
            border.width: 1
            border.color: caffeineWidget.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: caffeineWidget.edge === "bottom" ? Item.Bottom
                : caffeineWidget.edge === "left" ? Item.Left
                : caffeineWidget.edge === "right" ? Item.Right : Item.Top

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
                        text: qsTr("Caffeine")
                        textFormat: Text.PlainText
                        color: caffeineWidget.settings.popupTextColor
                        font: caffeineWidget.settings.popupTitleFont
                    }

                    Button {
                        text: caffeineWidget.isAwake ? qsTr("Turn Off") : qsTr("Turn On")
                        highlighted: caffeineWidget.isAwake
                        onClicked: if (caffeineWidget.service) caffeineWidget.service.toggle()
                    }
                }

                Text {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.bottomMargin: 10
                    text: caffeineWidget.description
                    textFormat: Text.PlainText
                    color: caffeineWidget.settings.popupSecondaryTextColor
                    font: caffeineWidget.settings.popupSmallFont
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: caffeineWidget.settings.popupDividerColor
                }

                Text {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.topMargin: 10
                    Layout.bottomMargin: 6
                    text: qsTr("Duration presets")
                    textFormat: Text.PlainText
                    color: caffeineWidget.settings.popupSecondaryTextColor
                    font: caffeineWidget.settings.popupSmallFont
                }

                GridLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.bottomMargin: 8
                    columns: 2
                    columnSpacing: 8
                    rowSpacing: 8

                    Repeater {
                        model: caffeineWidget.settings.presets

                        delegate: Button {
                            id: presetBtn
                            required property int modelData
                            Layout.fillWidth: true
                            text: presetBtn.modelData >= 60 && presetBtn.modelData % 60 === 0
                                ? qsTr("%1h").arg(presetBtn.modelData / 60)
                                : qsTr("%1m").arg(presetBtn.modelData)
                            onClicked: caffeineWidget.startPreset(presetBtn.modelData)
                        }
                    }
                }

                Button {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.bottomMargin: 12
                    text: qsTr("Keep awake indefinitely")
                    onClicked: caffeineWidget.startPreset(0)
                }
            }
        }
    }
}
