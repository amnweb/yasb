pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: obs

    component PopupIcons: QtObject {
        property string record
        property string paused
        property string stream
        property string replayBuffer
        property string virtualCam
        property string studioMode
        property string scene
        property string microphone
        property string desktopAudio
    }

    component Settings: QtObject {
        required property Theme theme

        // The address of the obs-websocket server. In OBS, see Tools > WebSocket Server Settings.
        property string host: "localhost"
        property int port: 4455
        // The password of the server. It can be read from an environment variable, for example
        // Environment.value("OBS_PASSWORD").
        property string password: ""
        // Hide the widget if OBS isn't running or its server is off
        property bool hideWhenDisconnected: true
        // Hide the widget if OBS isn't recording or streaming and the replay buffer is off
        property bool hideWhenIdle: false
        property bool blinkingIcon: true
        property bool showRecordTime: true
        property bool showStreamTime: true
        property bool showSceneName: false
        // Show an icon on the bar while the replay buffer, virtual camera or studio mode is on
        property bool showReplayBuffer: true
        property bool showVirtualCam: false
        property bool showStudioMode: false
        property bool tooltip: true
        // Icons on the bar. icon is shown when OBS isn't recording or streaming.
        property string icon: "\ue7c8"
        property string pausedIcon: "\ue769"
        property string streamIcon: "\ue93e"
        property string replayBufferIcon: "\ue81c"
        property string virtualCamIcon: "\ue714"
        property string studioModeIcon: "\ue7f4"
        // A hotkey that opens the popup, for example "alt+shift+o"
        property string hotkey: ""
        // Hotkey for starting and stopping the recording
        property string recordHotkey: ""
        // Hotkey for pausing and resuming the recording
        property string pauseHotkey: ""
        // Hotkey for starting and stopping the stream
        property string streamHotkey: ""
        // Hotkey for starting and stopping the replay buffer
        property string replayBufferHotkey: ""
        // Hotkey for saving the replay buffer to a file
        property string saveReplayHotkey: ""
        // Hotkey for turning the virtual camera on and off
        property string virtualCamHotkey: ""
        // Hotkey for turning studio mode on and off
        property string studioModeHotkey: ""
        property int popupWidth: 324
        // Alignment of the popup with the widget: left, center or right. On a vertical bar: top, center or bottom.
        property string popupAlignment: "center"
        property color liveColor: theme.colors.critical
        property color pausedColor: theme.colors.warning
        // Text on the bar. By default it uses the color of the theme and the font of the bar. Properties set in font
        // override the bar's font.
        property color textColor: theme.colors.text
        property font font
        // Icons use the icon font of the theme. Properties set here override it.
        property int iconSize: theme.bar.iconFont.pixelSize
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
        // Text of the buttons that start or stop something
        property color strongTextColor: theme.colors.textOnAccent
        // The popup. Defaults to the colors of the theme.
        property color popupColor: theme.popup.background
        property color popupBorderColor: theme.popup.border
        property color popupTextColor: theme.colors.text
        property real popupRadius: theme.popup.radius
        property real popupGap: theme.popup.gap
        // Text in the popup. By default it uses the font family of the theme.
        property font popupFont
        popupFont.family: theme.popup.font.family
        popupFont.pixelSize: 13
        property font popupSmallFont
        popupSmallFont.family: theme.popup.font.family
        popupSmallFont.pixelSize: 12
        property int popupOpenDuration: theme.popup.openDuration
        property int popupCloseDuration: theme.popup.closeDuration
        property color popupSecondaryBackgroundColor: theme.colors.backgroundSecondary
        property color popupCardColor: theme.colors.card
        property color popupCardBorderColor: theme.colors.cardBorder
        property color popupDividerColor: theme.colors.divider
        property color popupTertiaryTextColor: theme.colors.textTertiary
        property color popupControlColor: theme.colors.control
        property color popupControlHoverColor: theme.colors.controlHover
        property color popupControlPressedColor: theme.colors.controlPressed
        property color popupControlBorderColor: theme.colors.controlBorder
        property font popupTitleFont
        popupTitleFont.family: theme.popup.font.family
        popupTitleFont.pixelSize: 16
        popupTitleFont.weight: 600
        readonly property PopupIcons popupIcons: PopupIcons {
            record: "\ue7c8"
            paused: "\ue769"
            stream: "\ue93e"
            replayBuffer: "\ue81c"
            virtualCam: "\ue714"
            studioMode: "\ue7f4"
            scene: "\ue8b9"
            microphone: "\ue720"
            desktopAudio: "\ue767"
        }
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
        // Size of the icons in the rows
        property int popupIconSize: 15
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: obs.theme
    }

    readonly property bool dark: theme.dark
    readonly property string edge: bar.edge

    readonly property bool recording: studio.recording.active
    readonly property bool paused: studio.recording.paused
    readonly property bool streaming: studio.streaming.active

    // Formats a duration in milliseconds, for example 12:48 or 1:04:10
    function clock(ms: real): string {
        const seconds = Math.floor(ms / 1000)
        const hours = Math.floor(seconds / 3600)
        const pad = value => String(value).padStart(2, "0")
        const minutes = pad(Math.floor(seconds / 60) % 60)
        return hours > 0 ? `${hours}:${minutes}:${pad(seconds % 60)}` : `${minutes}:${pad(seconds % 60)}`
    }

    function placePopup() {
        popup.place(obs, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
            return
        }
        studio.refresh()
        placePopup()
        popup.open()
    }

    // A hidden widget must not use space on the bar, because the slot reserves the implicit size
    readonly property bool shown: !(settings.hideWhenDisconnected && !studio.connected)
        && !(settings.hideWhenIdle && !recording && !streaming && !studio.replayBuffer.active)

    implicitWidth: shown ? row.implicitWidth : 0
    implicitHeight: shown ? row.implicitHeight : 0
    visible: shown
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("OBS Studio")
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()

    Component.onDestruction: popup.hide()

    ObsStudio {
        id: studio

        host: obs.settings.host
        port: obs.settings.port
        password: obs.settings.password
        onReplaySaved: savedTimer.restart()
    }

    Timer {
        id: savedTimer

        interval: 3000
    }

    Hotkey {
        keys: obs.settings.hotkey
        onActivated: obs.togglePopup()
    }

    Hotkey {
        keys: obs.settings.recordHotkey
        onActivated: studio.toggleRecord()
    }

    Hotkey {
        keys: obs.settings.pauseHotkey
        onActivated: studio.toggleRecordPause()
    }

    Hotkey {
        keys: obs.settings.streamHotkey
        onActivated: studio.toggleStream()
    }

    Hotkey {
        keys: obs.settings.replayBufferHotkey
        onActivated: studio.toggleReplayBuffer()
    }

    Hotkey {
        keys: obs.settings.saveReplayHotkey
        onActivated: studio.saveReplay()
    }

    Hotkey {
        keys: obs.settings.virtualCamHotkey
        onActivated: studio.toggleVirtualCam()
    }

    Hotkey {
        keys: obs.settings.studioModeHotkey
        onActivated: studio.toggleStudioMode()
    }

    Connections {
        target: obs.Window.window

        function onVisibleChanged() {
            if (!obs.Window.window?.visible)
                popup.hide()
        }

        function onXChanged() {
            if (popup.visible)
                obs.placePopup()
        }

        function onYChanged() {
            if (popup.visible)
                obs.placePopup()
        }
    }

    // Keep the popup next to the widget when its height changes
    Connections {
        target: popup

        function onHeightChanged() {
            if (popup.visible)
                obs.placePopup()
        }
    }

    component Glyph: Text {
        id: glyph

        property font iconFont: obs.settings.iconFont

        textFormat: Text.PlainText
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        font.family: glyph.iconFont.family
        font.weight: glyph.iconFont.weight
        font.variableAxes: glyph.iconFont.variableAxes
    }

    // The red dot for a recording. It blinks while recording if blinkingIcon is on.
    component RecordDot: Rectangle {
        id: dot

        property bool blinking: false

        implicitWidth: 9
        implicitHeight: 9
        radius: width / 2
        color: obs.settings.liveColor

        SequentialAnimation on opacity {
            running: dot.blinking
            loops: Animation.Infinite
            onRunningChanged: {
                if (!running)
                    dot.opacity = 1
            }
            NumberAnimation { to: 0.25; duration: 600; easing.type: Easing.InOutSine }
            NumberAnimation { to: 1; duration: 600; easing.type: Easing.InOutSine }
        }
    }

    // Text in the popup with the primary or secondary color
    component PopupText: Text {
        property bool muted: false

        Layout.minimumWidth: 0
        Layout.alignment: Qt.AlignBaseline
        textFormat: Text.PlainText
        elide: Text.ElideRight
        color: muted ? obs.settings.popupTertiaryTextColor : obs.settings.popupTextColor
        font: obs.settings.popupFont
    }

    component CardRow: RowLayout {
        Layout.fillWidth: true
        Layout.preferredHeight: 44
        Layout.leftMargin: 12
        Layout.rightMargin: 12
        spacing: 10
    }

    component RowIcon: Glyph {
        Layout.preferredWidth: 16
        color: obs.settings.popupTertiaryTextColor
        iconFont: obs.settings.popupIconFont
        font.pixelSize: obs.settings.popupIconSize
    }

    component Card: Rectangle {
        Layout.fillWidth: true
        Layout.leftMargin: 12
        Layout.rightMargin: 12
        radius: 8
        color: obs.settings.popupCardColor
        border.width: 1
        border.color: obs.settings.popupCardBorderColor
    }

    // The line above every row in a card except the first
    component RowSeparator: Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: obs.settings.popupDividerColor
    }

    // A small button with a border. If strong is set, it is filled with the live color.
    component SmallButton: Rectangle {
        id: button

        property string text
        property bool strong: false
        signal clicked

        Layout.alignment: Qt.AlignBaseline
        implicitWidth: buttonText.implicitWidth + 20
        implicitHeight: 26
        baselineOffset: buttonText.y + buttonText.baselineOffset
        radius: 4
        color: strong ? Qt.darker(obs.settings.liveColor, buttonArea.pressed ? 1.2 : buttonArea.containsMouse ? 1.1 : 1)
            : buttonArea.pressed ? obs.settings.popupControlPressedColor : buttonArea.containsMouse ? obs.settings.popupControlHoverColor : obs.settings.popupControlColor
        border.width: 1
        border.color: strong ? "transparent" : obs.settings.popupControlBorderColor
        Accessible.role: Accessible.Button
        Accessible.name: text
        Accessible.onPressAction: button.clicked()

        Text {
            id: buttonText

            anchors.centerIn: parent
            text: button.text
            textFormat: Text.PlainText
            color: button.strong ? obs.settings.strongTextColor : obs.settings.popupTextColor
            font: obs.settings.popupSmallFont
        }

        MouseArea {
            id: buttonArea

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: button.clicked()
        }
    }

    component SwitchRow: CardRow {
        id: switchRow

        property string icon
        property string text
        property bool checked: false
        signal toggled

        Layout.rightMargin: 8

        RowIcon {
            text: switchRow.icon
        }

        PopupText {
            Layout.fillWidth: true
            text: switchRow.text
        }

        Switch {
            Layout.alignment: Qt.AlignBaseline
            checked: switchRow.checked
            Accessible.name: switchRow.text
            onToggled: {
                switchRow.toggled()
                checked = Qt.binding(() => switchRow.checked)
            }
        }
    }

    GridLayout {
        id: row

        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        flow: obs.bar.vertical ? GridLayout.TopToBottom : GridLayout.LeftToRight
        columnSpacing: 10
        rowSpacing: 10

        // Shown if OBS isn't recording or streaming. The icon is dimmed if there is no connection to OBS.
        Glyph {
            objectName: "idle"
            Layout.alignment: Qt.AlignCenter
            visible: text !== "" && !obs.recording && !obs.streaming
            text: obs.settings.icon
            color: obs.settings.textColor
            opacity: studio.connected ? 1 : 0.4
            font.pixelSize: obs.settings.iconSize
        }

        RowLayout {
            objectName: "recording"
            Layout.alignment: Qt.AlignCenter
            visible: obs.recording
            spacing: 6

            RecordDot {
                visible: !obs.paused
                blinking: obs.settings.blinkingIcon && obs.recording && !obs.paused
            }

            Glyph {
                visible: text !== "" && obs.paused
                text: obs.settings.pausedIcon
                color: obs.settings.pausedColor
                font.pixelSize: sceneLabel.font.pixelSize
            }

            Label {
                visible: obs.settings.showRecordTime && !obs.bar.vertical
                text: obs.clock(studio.recording.duration)
                textFormat: Text.PlainText
                color: obs.settings.textColor
                font: obs.settings.font
                opacity: obs.paused ? 0.7 : 1
            }
        }

        RowLayout {
            objectName: "streaming"
            Layout.alignment: Qt.AlignCenter
            visible: obs.streaming
            spacing: 6

            Glyph {
                visible: text !== ""
                text: obs.settings.streamIcon
                color: obs.settings.liveColor
                font.pixelSize: obs.settings.iconSize
            }

            Label {
                visible: obs.settings.showStreamTime && !obs.bar.vertical
                text: obs.clock(studio.streaming.duration)
                textFormat: Text.PlainText
                color: obs.settings.textColor
                font: obs.settings.font
            }
        }

        Glyph {
            Layout.alignment: Qt.AlignCenter
            visible: text !== "" && obs.settings.showReplayBuffer && studio.replayBuffer.active
            text: obs.settings.replayBufferIcon
            color: obs.settings.liveColor
            font.pixelSize: obs.settings.iconSize
        }

        Glyph {
            Layout.alignment: Qt.AlignCenter
            visible: text !== "" && obs.settings.showVirtualCam && studio.virtualCam
            text: obs.settings.virtualCamIcon
            color: obs.settings.textColor
            font.pixelSize: obs.settings.iconSize
        }

        Glyph {
            Layout.alignment: Qt.AlignCenter
            visible: text !== "" && obs.settings.showStudioMode && studio.studioMode
            text: obs.settings.studioModeIcon
            color: obs.settings.textColor
            font.pixelSize: obs.settings.iconSize
        }

        Label {
            id: sceneLabel

            objectName: "scene"
            Layout.alignment: Qt.AlignCenter
            visible: obs.settings.showSceneName && studio.scene !== "" && !obs.bar.vertical
            text: studio.scene
            textFormat: Text.PlainText
            color: obs.settings.textColor
            font: obs.settings.font
            opacity: 0.7
        }
    }

    MouseArea {
        id: area

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: obs.togglePopup()
    }

    ToolTip {
        popupType: Popup.Window
        visible: obs.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: !studio.connected ? qsTr("OBS is not connected")
            : [obs.recording ? (obs.paused ? qsTr("Recording paused") : qsTr("Recording")) : qsTr("Not recording"),
                obs.streaming ? qsTr("Streaming") : "",
                studio.scene !== "" ? qsTr("Scene: %1").arg(studio.scene) : ""].filter(line => line).join("\n")
        // On the side facing away from the screen edge
        x: obs.edge === "left" ? obs.width + 6 : obs.edge === "right" ? -implicitWidth - 6 : (obs.width - implicitWidth) / 2
        y: obs.bar.vertical ? (obs.height - implicitHeight) / 2 : obs.edge === "bottom" ? -implicitHeight - 6 : obs.height + 6
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        objectName: "popup"
        title: qsTr("OBS Studio")
        width: obs.settings.popupWidth
        height: popupContent.implicitHeight
        anchor: obs
        font: obs.settings.popupFont
        theme: obs.theme
        backdropItem: surface
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: obs.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: obs.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }

        Rectangle {
            id: surface

            anchors.fill: parent
            radius: obs.settings.popupRadius
            color: obs.settings.popupColor
            border.width: 1
            border.color: obs.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: obs.edge === "bottom" ? Item.Bottom : obs.edge === "left" ? Item.Left
                : obs.edge === "right" ? Item.Right : Item.Top
            clip: true

            ColumnLayout {
                id: popupContent

                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 0

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.topMargin: 12
                    Layout.bottomMargin: 10
                    spacing: 2

                    PopupText {
                        Layout.fillWidth: true
                        text: qsTr("OBS Studio")
                        font: obs.settings.popupTitleFont
                    }

                    PopupText {
                        Layout.fillWidth: true
                        visible: !studio.connected
                        text: qsTr("Not connected")
                        muted: true
                        font: obs.settings.popupSmallFont
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: obs.settings.popupDividerColor
                }

                // Shown if OBS isn't running, its server is off or the password is wrong
                PopupText {
                    objectName: "disconnected"
                    Layout.fillWidth: true
                    Layout.margins: 16
                    visible: !studio.connected
                    text: studio.error !== "" ? studio.error
                        : qsTr("Start OBS and turn on its WebSocket server under Tools > WebSocket Server Settings.")
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    muted: studio.error === ""
                    color: studio.error !== "" ? obs.settings.liveColor : obs.settings.popupTertiaryTextColor
                    font: obs.settings.popupSmallFont
                }

                // Controls for recording, streaming and the replay buffer
                Card {
                    Layout.topMargin: 12
                    visible: studio.connected
                    implicitHeight: outputs.implicitHeight + 2

                    ColumnLayout {
                        id: outputs

                        anchors.fill: parent
                        anchors.margins: 1
                        spacing: 0

                        CardRow {
                            objectName: "recordRow"

                            Item {
                                implicitWidth: 16
                                implicitHeight: 16

                                RecordDot {
                                    anchors.centerIn: parent
                                    implicitWidth: 10
                                    implicitHeight: 10
                                    visible: obs.recording && !obs.paused
                                    blinking: false
                                }

                                Glyph {
                                    anchors.centerIn: parent
                                    visible: !obs.recording || obs.paused
                                    text: obs.paused ? obs.settings.popupIcons.paused : obs.settings.popupIcons.record
                                    color: obs.paused ? obs.settings.pausedColor : obs.settings.popupTertiaryTextColor
                                    iconFont: obs.settings.popupIconFont
                                    font.pixelSize: obs.settings.popupIconSize
                                }
                            }

                            PopupText {
                                text: !obs.recording ? qsTr("Not recording") : obs.paused ? qsTr("Paused") : qsTr("Recording")
                            }

                            PopupText {
                                Layout.fillWidth: true
                                text: obs.recording ? obs.clock(studio.recording.duration) : ""
                                muted: true
                                font: obs.settings.popupSmallFont
                            }

                            SmallButton {
                                visible: obs.recording
                                text: obs.paused ? qsTr("Resume") : qsTr("Pause")
                                onClicked: studio.toggleRecordPause()
                            }

                            SmallButton {
                                text: obs.recording ? qsTr("Stop") : qsTr("Start")
                                strong: obs.recording
                                onClicked: studio.toggleRecord()
                            }
                        }

                        RowSeparator {}

                        CardRow {
                            objectName: "streamRow"

                            RowIcon {
                                text: obs.settings.popupIcons.stream
                                color: obs.streaming ? obs.settings.liveColor : obs.settings.popupTertiaryTextColor
                            }

                            PopupText {
                                text: !obs.streaming ? qsTr("Not streaming")
                                    : studio.streaming.reconnecting ? qsTr("Reconnecting...") : qsTr("Streaming")
                            }

                            PopupText {
                                Layout.fillWidth: true
                                text: !obs.streaming ? "" : [obs.clock(studio.streaming.duration),
                                    studio.streaming.skippedFrames > 0 ? qsTr("%1 dropped").arg(studio.streaming.skippedFrames) : ""]
                                    .filter(part => part).join(" · ")
                                muted: true
                                font: obs.settings.popupSmallFont
                            }

                            SmallButton {
                                text: obs.streaming ? qsTr("Stop") : qsTr("Start")
                                strong: obs.streaming
                                onClicked: studio.toggleStream()
                            }
                        }

                        RowSeparator {
                            visible: studio.replayBuffer.available
                        }

                        CardRow {
                            objectName: "replayRow"
                            visible: studio.replayBuffer.available

                            RowIcon {
                                text: obs.settings.popupIcons.replayBuffer
                                color: studio.replayBuffer.active ? obs.settings.liveColor : obs.settings.popupTertiaryTextColor
                            }

                            PopupText {
                                text: qsTr("Replay buffer")
                            }

                            PopupText {
                                Layout.fillWidth: true
                                text: savedTimer.running ? qsTr("Saved") : ""
                                muted: true
                                font: obs.settings.popupSmallFont
                            }

                            SmallButton {
                                visible: studio.replayBuffer.active
                                text: qsTr("Save")
                                onClicked: studio.saveReplay()
                            }

                            SmallButton {
                                text: studio.replayBuffer.active ? qsTr("Stop") : qsTr("Start")
                                strong: studio.replayBuffer.active
                                onClicked: studio.toggleReplayBuffer()
                            }
                        }
                    }
                }

                Card {
                    Layout.topMargin: 8
                    visible: studio.connected
                    implicitHeight: switches.implicitHeight + 2

                    ColumnLayout {
                        id: switches

                        anchors.fill: parent
                        anchors.margins: 1
                        spacing: 0

                        CardRow {
                            RowIcon {
                                text: obs.settings.popupIcons.scene
                            }

                            PopupText {
                                Layout.fillWidth: true
                                text: qsTr("Scene")
                            }

                            ComboBox {
                                id: sceneBox

                                objectName: "scenes"
                                Layout.alignment: Qt.AlignBaseline
                                Layout.preferredWidth: 160
                                implicitHeight: 28
                                topPadding: 0
                                bottomPadding: 0
                                font: obs.settings.popupFont
                                model: studio.scenes
                                currentIndex: studio.scenes.indexOf(studio.scene)
                                popup.popupType: Popup.Window
                                popup.onAboutToShow: sceneBox.popup.contentItem.Window.window?.raise()
                                Accessible.name: qsTr("Scene")
                                onActivated: studio.showScene(currentText)
                            }
                        }

                        RowSeparator {}

                        SwitchRow {
                            objectName: "virtualCam"
                            icon: obs.settings.popupIcons.virtualCam
                            text: qsTr("Virtual camera")
                            checked: studio.virtualCam
                            onToggled: studio.toggleVirtualCam()
                        }

                        RowSeparator {}

                        SwitchRow {
                            objectName: "studioMode"
                            icon: obs.settings.popupIcons.studioMode
                            text: qsTr("Studio mode")
                            checked: studio.studioMode
                            onToggled: studio.toggleStudioMode()
                        }

                        RowSeparator {
                            visible: studio.microphone.name !== ""
                        }

                        SwitchRow {
                            objectName: "microphone"
                            visible: studio.microphone.name !== ""
                            icon: obs.settings.popupIcons.microphone
                            text: qsTr("Microphone")
                            checked: !studio.microphone.muted
                            onToggled: studio.toggleMicrophone()
                        }

                        RowSeparator {
                            visible: studio.desktopAudio.name !== ""
                        }

                        SwitchRow {
                            objectName: "desktopAudio"
                            visible: studio.desktopAudio.name !== ""
                            icon: obs.settings.popupIcons.desktopAudio
                            text: qsTr("Desktop audio")
                            checked: !studio.desktopAudio.muted
                            onToggled: studio.toggleDesktopAudio()
                        }
                    }
                }

                // The darker footer, like in the other popups
                Rectangle {
                    Layout.fillWidth: true
                    Layout.topMargin: 12
                    Layout.leftMargin: 1
                    Layout.rightMargin: 1
                    Layout.bottomMargin: 1
                    implicitHeight: 40
                    bottomLeftRadius: obs.settings.popupRadius - 1
                    bottomRightRadius: obs.settings.popupRadius - 1
                    color: obs.settings.popupSecondaryBackgroundColor

                    Rectangle {
                        width: parent.width
                        height: 1
                        color: obs.settings.popupDividerColor
                    }

                    PopupText {
                        x: 16
                        anchors.verticalCenter: parent.verticalCenter
                        text: `${obs.settings.host}:${obs.settings.port}`
                        muted: true
                        font: obs.settings.popupSmallFont
                    }

                    PopupText {
                        anchors.right: parent.right
                        anchors.rightMargin: 16
                        anchors.verticalCenter: parent.verticalCenter
                        text: studio.connected ? qsTr("Connected") : qsTr("Not connected")
                        muted: true
                        font: obs.settings.popupSmallFont
                    }
                }
            }
        }
    }
}
