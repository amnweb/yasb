pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: pomodoroWidget

    component Settings: QtObject {
        required property Theme theme

        property int workDuration: 25
        property int shortBreakDuration: 5
        property int longBreakDuration: 15
        property int longBreakInterval: 4
        property bool autoStart: true
        property bool showNotification: true
        property bool soundNotification: true

        // Label placeholders: {remaining}, {session}, {mode}
        property string label: "{remaining}"
        property string alternateLabel: "{mode} · {remaining}"
        property string workIcon: "\uf252"
        property string breakIcon: "\uf253"
        property string pausedIcon: "\uf254"
        property int iconSize: theme.bar.iconFont.pixelSize
        property bool tooltip: true
        property string hotkey: ""
        property string alternateHotkey: ""
        property int popupWidth: 280
        property string popupAlignment: "center"
        property color textColor: theme.colors.text
        property color workColor: theme.colors.success
        property color breakColor: theme.colors.accent
        property color pausedColor: theme.colors.textTertiary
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
        property color popupDividerColor: theme.colors.divider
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
        property font timerFont
        timerFont.family: theme.popup.font.family
        timerFont.pixelSize: 36
        timerFont.weight: 600
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: pomodoroWidget.theme
    }

    property bool showAlternate: false
    readonly property string edge: bar.edge
    readonly property bool isBreak: service.mode !== "work"
    readonly property string modeLabel: service.mode === "longBreak"
        ? qsTr("Long Break")
        : service.mode === "shortBreak" ? qsTr("Short Break") : qsTr("Focus")
    readonly property string currentIcon: !service.running
        ? settings.pausedIcon
        : isBreak ? settings.breakIcon : settings.workIcon
    readonly property color activeColor: !service.running
        ? settings.pausedColor
        : isBreak ? settings.breakColor : settings.workColor
    readonly property string description: qsTr("%1 · %2 (%3 sessions)")
        .arg(modeLabel).arg(service.formattedTime).arg(service.completedSessions)

    readonly property var timerSettings: [
        settings.workDuration,
        settings.shortBreakDuration,
        settings.longBreakDuration,
        settings.longBreakInterval,
        settings.autoStart
    ]

    function configureTimer() {
        service.configure(...timerSettings)
    }

    function labelText(template: string): string {
        return template
            .replace(/\{remaining\}/g, service.formattedTime)
            .replace(/\{session\}/g, String(service.completedSessions))
            .replace(/\{mode\}/g, modeLabel)
    }

    function placePopup() {
        popup.place(pomodoroWidget, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
        } else {
            placePopup()
            popup.open()
        }
    }

    onTimerSettingsChanged: Qt.callLater(pomodoroWidget.configureTimer)
    Component.onCompleted: Qt.callLater(pomodoroWidget.configureTimer)
    Component.onDestruction: popup.hide()

    implicitWidth: barRow.implicitWidth
    implicitHeight: barRow.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: description
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: service.toggle()
    Keys.onSpacePressed: service.toggle()

    readonly property QtObject service: pomodoroWidget.bar.context.createService("PomodoroTimer", pomodoroWidget)
    Binding { target: pomodoroWidget.service; property: "objectName"; value: "service" }

    Connections {
        target: pomodoroWidget.service

        function onSessionFinished(finishedMode: string, nextMode: string) {
            if (pomodoroWidget.settings.soundNotification)
                Notifier.playSound()
            if (pomodoroWidget.settings.showNotification) {
                const title = finishedMode === "work" ? qsTr("Focus session complete") : qsTr("Break complete")
                const body = nextMode === "work" ? qsTr("Time to focus") : qsTr("Time for a break")
                Notifier.toast(title, body)
            }
        }
    }

    Hotkey { keys: pomodoroWidget.settings.hotkey; onActivated: pomodoroWidget.togglePopup() }
    Hotkey { keys: pomodoroWidget.settings.alternateHotkey; onActivated: pomodoroWidget.showAlternate = !pomodoroWidget.showAlternate }

    Connections {
        target: pomodoroWidget.Window.window
        function onVisibleChanged() { if (!pomodoroWidget.Window.window?.visible) popup.hide() }
        function onXChanged() { if (popup.visible) pomodoroWidget.placePopup() }
        function onYChanged() { if (popup.visible) pomodoroWidget.placePopup() }
    }

    Row {
        id: barRow
        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            visible: pomodoroWidget.currentIcon !== ""
            text: pomodoroWidget.currentIcon
            textFormat: Text.PlainText
            color: pomodoroWidget.activeColor
            font.family: pomodoroWidget.settings.iconFont.family
            font.weight: pomodoroWidget.settings.iconFont.weight
            font.variableAxes: pomodoroWidget.settings.iconFont.variableAxes
            font.pixelSize: pomodoroWidget.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            text: pomodoroWidget.labelText(pomodoroWidget.showAlternate ? pomodoroWidget.settings.alternateLabel : pomodoroWidget.settings.label)
            visible: text !== "" && (!pomodoroWidget.bar.vertical || pomodoroWidget.currentIcon === "")
            textFormat: Text.PlainText
            color: pomodoroWidget.settings.textColor
            font: pomodoroWidget.settings.font
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        onClicked: mouse => {
            if (mouse.button === Qt.LeftButton)
                pomodoroWidget.togglePopup()
            else if (mouse.button === Qt.MiddleButton)
                service.reset()
            else
                service.toggle()
        }
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: pomodoroWidget.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: pomodoroWidget.description
        x: pomodoroWidget.edge === "left" ? pomodoroWidget.width + 6 : pomodoroWidget.edge === "right" ? -implicitWidth - 6 : (pomodoroWidget.width - implicitWidth) / 2
        y: pomodoroWidget.bar.vertical ? (pomodoroWidget.height - implicitHeight) / 2 : pomodoroWidget.edge === "bottom" ? -implicitHeight - 6 : pomodoroWidget.height + 6
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        objectName: "popup"
        title: qsTr("Pomodoro")
        anchor: pomodoroWidget
        font: pomodoroWidget.settings.popupFont
        theme: pomodoroWidget.theme
        backdropItem: panel
        width: Math.min(Math.max(240, pomodoroWidget.settings.popupWidth), pomodoroWidget.Screen.width - 32)
        height: Math.min(popupContent.implicitHeight, pomodoroWidget.Screen.desktopAvailableHeight - 40)
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: pomodoroWidget.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: pomodoroWidget.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: { if (!visible) reveal = 0 }
        onHeightChanged: { if (visible) pomodoroWidget.placePopup() }
        onWidthChanged: { if (visible) pomodoroWidget.placePopup() }

        Rectangle {
            id: panel
            anchors.fill: parent
            radius: pomodoroWidget.settings.popupRadius
            color: pomodoroWidget.settings.popupColor
            border.width: 1
            border.color: pomodoroWidget.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: pomodoroWidget.edge === "bottom" ? Item.Bottom : pomodoroWidget.edge === "left" ? Item.Left
                : pomodoroWidget.edge === "right" ? Item.Right : Item.Top
            clip: true

            component PopupText: Text {
                color: pomodoroWidget.settings.popupTextColor
                font: pomodoroWidget.settings.popupFont
                textFormat: Text.PlainText
            }

            ColumnLayout {
                id: popupContent
                anchors.fill: parent
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.topMargin: 12
                    Layout.bottomMargin: 8

                    PopupText {
                        Layout.fillWidth: true
                        text: pomodoroWidget.modeLabel
                        font: pomodoroWidget.settings.popupTitleFont
                    }

                    PopupText {
                        text: qsTr("%1 done").arg(service.completedSessions)
                        font: pomodoroWidget.settings.popupSmallFont
                        color: pomodoroWidget.settings.popupTertiaryTextColor
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: pomodoroWidget.settings.popupDividerColor
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: 16
                    spacing: 12

                    PopupText {
                        Layout.alignment: Qt.AlignHCenter
                        text: service.formattedTime
                        font: pomodoroWidget.settings.timerFont
                        color: pomodoroWidget.activeColor
                    }

                    ProgressBar {
                        Layout.fillWidth: true
                        from: 0
                        to: 1
                        value: service.progress
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Button {
                            Layout.fillWidth: true
                            highlighted: true
                            text: service.running ? qsTr("Pause") : qsTr("Start")
                            onClicked: service.toggle()
                        }

                        Button {
                            text: qsTr("Skip")
                            onClicked: service.skip()
                        }

                        Button {
                            text: qsTr("Reset")
                            onClicked: service.reset()
                        }
                    }
                }
            }
        }
    }
}
