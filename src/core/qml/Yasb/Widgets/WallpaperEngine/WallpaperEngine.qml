pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: wallpaperEngine

    component Settings: QtObject {
        required property Theme theme

        property string icon: "\ue91b"
        property string enginePath: "wallpaper64.exe"
        property string label: "Wallpaper"
        property bool tooltip: true

        property color textColor: theme.colors.text
        property color activeColor: theme.colors.accent
        property color pausedColor: theme.colors.textTertiary
        property font font
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
        property int iconSize: theme.bar.iconFont.pixelSize

        property int popupWidth: 256
        property string popupAlignment: "center"
        property color popupColor: theme.popup.background
        property color popupBorderColor: theme.popup.border
        property color popupTextColor: theme.colors.text
        property color popupSecondaryTextColor: theme.colors.textSecondary
        property color popupDividerColor: theme.colors.divider
        property color popupControlColor: theme.colors.control
        property color popupControlHoverColor: theme.colors.controlHover
        property color popupControlBorderColor: theme.colors.controlBorder
        property color popupTextOnAccentColor: theme.colors.textOnAccent
        property real popupRadius: theme.popup.radius
        property real popupGap: theme.popup.gap
        property int popupOpenDuration: theme.popup.openDuration
        property int popupCloseDuration: theme.popup.closeDuration
        property font popupFont
        popupFont.family: theme.popup.font.family
        popupFont.pixelSize: 13
        property font popupTitleFont
        popupTitleFont.family: theme.popup.font.family
        popupTitleFont.pixelSize: 15
        popupTitleFont.weight: 600
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: wallpaperEngine.theme
    }

    readonly property string edge: bar.edge
    property bool paused: false
    property bool muted: false

    function sendControl(action: string) {
        controlProc.command = [settings.enginePath, "-control", action]
        controlProc.start()
    }

    function togglePlayPause() {
        paused = !paused
        sendControl(paused ? "pause" : "play")
    }

    function toggleMute() {
        muted = !muted
        sendControl(muted ? "mute" : "unmute")
    }

    function nextWallpaper() {
        sendControl("nextWallpaper")
    }

    function stopEngine() {
        paused = true
        sendControl("stop")
    }

    function placePopup() {
        popup.place(wallpaperEngine, edge, settings.popupGap, settings.popupAlignment)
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
    Accessible.name: qsTr("Wallpaper Engine: %1").arg(paused ? qsTr("Paused") : qsTr("Playing"))
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePlayPause()
    Keys.onSpacePressed: togglePopup()

    Component.onDestruction: popup.hide()

    Process {
        id: controlProc

        shell: false
    }

    Connections {
        target: wallpaperEngine.Window.window
        function onVisibleChanged() {
            if (!wallpaperEngine.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) wallpaperEngine.placePopup() }
        function onYChanged() { if (popup.visible) wallpaperEngine.placePopup() }
    }

    Connections {
        target: popup
        function onHeightChanged() { if (popup.visible) wallpaperEngine.placePopup() }
    }

    Row {
        id: barRow

        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: wallpaperEngine.settings.icon
            textFormat: Text.PlainText
            color: wallpaperEngine.paused ? wallpaperEngine.settings.pausedColor : wallpaperEngine.settings.activeColor
            font.family: wallpaperEngine.settings.iconFont.family
            font.weight: wallpaperEngine.settings.iconFont.weight
            font.variableAxes: wallpaperEngine.settings.iconFont.variableAxes
            font.pixelSize: wallpaperEngine.settings.iconSize
        }

        Label {
            anchors.verticalCenter: parent.verticalCenter
            visible: !wallpaperEngine.bar.vertical && wallpaperEngine.settings.label !== ""
            text: wallpaperEngine.settings.label
            textFormat: Text.PlainText
            color: wallpaperEngine.paused ? wallpaperEngine.settings.pausedColor : wallpaperEngine.settings.textColor
            font: wallpaperEngine.settings.font
        }
    }

    MouseArea {
        id: area

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            if (mouse.button === Qt.RightButton)
                wallpaperEngine.togglePlayPause()
            else
                wallpaperEngine.togglePopup()
        }
    }

    ToolTip {
        popupType: Popup.Window
        visible: wallpaperEngine.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: qsTr("Wallpaper Engine · %1\nRight-click to play/pause").arg(wallpaperEngine.paused ? qsTr("Paused") : qsTr("Playing"))
        x: wallpaperEngine.edge === "left" ? wallpaperEngine.width + wallpaperEngine.settings.popupGap
            : wallpaperEngine.edge === "right" ? -implicitWidth - wallpaperEngine.settings.popupGap : (wallpaperEngine.width - implicitWidth) / 2
        y: wallpaperEngine.bar.vertical ? (wallpaperEngine.height - implicitHeight) / 2
            : wallpaperEngine.edge === "bottom" ? -implicitHeight - wallpaperEngine.settings.popupGap : wallpaperEngine.height + wallpaperEngine.settings.popupGap
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        title: "Wallpaper Engine"
        width: wallpaperEngine.settings.popupWidth
        height: popupContent.implicitHeight
        anchor: wallpaperEngine
        font: wallpaperEngine.settings.popupFont
        theme: wallpaperEngine.theme
        backdropItem: surface
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: wallpaperEngine.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: wallpaperEngine.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }

        Rectangle {
            id: surface

            anchors.fill: parent
            radius: wallpaperEngine.settings.popupRadius
            color: wallpaperEngine.settings.popupColor
            border.width: 1
            border.color: wallpaperEngine.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.9 + popup.reveal * 0.1
            transformOrigin: wallpaperEngine.edge === "bottom" ? Item.Bottom
                : wallpaperEngine.edge === "left" ? Item.Left
                : wallpaperEngine.edge === "right" ? Item.Right : Item.Top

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
                        text: qsTr("Wallpaper Engine")
                        textFormat: Text.PlainText
                        color: wallpaperEngine.settings.popupTextColor
                        font: wallpaperEngine.settings.popupTitleFont
                    }

                    Text {
                        text: wallpaperEngine.paused ? qsTr("Paused") : qsTr("Playing")
                        textFormat: Text.PlainText
                        color: wallpaperEngine.paused ? wallpaperEngine.settings.pausedColor : wallpaperEngine.settings.activeColor
                        font: wallpaperEngine.settings.popupFont
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: wallpaperEngine.settings.popupDividerColor
                }

                GridLayout {
                    Layout.fillWidth: true
                    Layout.margins: 14
                    columns: 2
                    rowSpacing: 8
                    columnSpacing: 8

                    Button {
                        Layout.fillWidth: true
                        text: wallpaperEngine.paused ? qsTr("Play") : qsTr("Pause")
                        leftPadding: 10
                        rightPadding: 10
                        topPadding: 6
                        bottomPadding: 6
                        font: wallpaperEngine.settings.popupFont
                        onClicked: wallpaperEngine.togglePlayPause()
                        background: Rectangle {
                            radius: 5
                            color: wallpaperEngine.settings.activeColor
                        }
                        contentItem: Text {
                            text: parent.text
                            textFormat: Text.PlainText
                            font: parent.font
                            color: wallpaperEngine.settings.popupTextOnAccentColor
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }

                    Button {
                        Layout.fillWidth: true
                        text: qsTr("Next")
                        leftPadding: 10
                        rightPadding: 10
                        topPadding: 6
                        bottomPadding: 6
                        font: wallpaperEngine.settings.popupFont
                        onClicked: wallpaperEngine.nextWallpaper()
                        background: Rectangle {
                            radius: 5
                            color: parent.hovered ? wallpaperEngine.settings.popupControlHoverColor : wallpaperEngine.settings.popupControlColor
                            border.width: 1
                            border.color: wallpaperEngine.settings.popupControlBorderColor
                        }
                        contentItem: Text {
                            text: parent.text
                            textFormat: Text.PlainText
                            font: parent.font
                            color: wallpaperEngine.settings.popupTextColor
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }

                    Button {
                        Layout.fillWidth: true
                        text: wallpaperEngine.muted ? qsTr("Unmute") : qsTr("Mute")
                        leftPadding: 10
                        rightPadding: 10
                        topPadding: 6
                        bottomPadding: 6
                        font: wallpaperEngine.settings.popupFont
                        onClicked: wallpaperEngine.toggleMute()
                        background: Rectangle {
                            radius: 5
                            color: parent.hovered ? wallpaperEngine.settings.popupControlHoverColor : wallpaperEngine.settings.popupControlColor
                            border.width: 1
                            border.color: wallpaperEngine.settings.popupControlBorderColor
                        }
                        contentItem: Text {
                            text: parent.text
                            textFormat: Text.PlainText
                            font: parent.font
                            color: wallpaperEngine.settings.popupTextColor
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }

                    Button {
                        Layout.fillWidth: true
                        text: qsTr("Stop")
                        leftPadding: 10
                        rightPadding: 10
                        topPadding: 6
                        bottomPadding: 6
                        font: wallpaperEngine.settings.popupFont
                        onClicked: wallpaperEngine.stopEngine()
                        background: Rectangle {
                            radius: 5
                            color: parent.hovered ? wallpaperEngine.settings.popupControlHoverColor : wallpaperEngine.settings.popupControlColor
                            border.width: 1
                            border.color: wallpaperEngine.settings.popupControlBorderColor
                        }
                        contentItem: Text {
                            text: parent.text
                            textFormat: Text.PlainText
                            font: parent.font
                            color: wallpaperEngine.settings.popupTextColor
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }
        }
    }
}
