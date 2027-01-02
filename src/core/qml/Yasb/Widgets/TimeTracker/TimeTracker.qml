pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: trackerWidget

    component Settings: QtObject {
        required property Theme theme

        property string icon: "\ue916"
        property int iconSize: theme.bar.iconFont.pixelSize
        property int checkInMinutes: 30
        property bool showCheckInBanner: true
        property string defaultProject: "General"
        property list<string> projects: ["General", "Dev", "Study"]
        property color activeColor: theme.colors.accent
        property color idleColor: theme.colors.textSecondary
        property color textColor: theme.colors.text
        property bool tooltip: true
        property string hotkey: ""
        property font font
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
        property int popupWidth: 320
        property string popupAlignment: "center"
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
        popupSmallFont.pixelSize: 11
        property font popupTitleFont
        popupTitleFont.family: theme.popup.font.family
        popupTitleFont.pixelSize: 16
        popupTitleFont.weight: 600
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
        property int popupIconSize: 14
        property string playIcon: "\ue768"
        property string stopIcon: "\ue71a"
        property string deleteIcon: "\ue74d"
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: trackerWidget.theme
    }

    readonly property string edge: bar.edge
    readonly property string stateFile: dataFolder.file("sessions.json")
    property bool running: false
    property int elapsedSeconds: 0
    property int lastCheckInSeconds: 0
    property bool checkInDue: false
    property string activeProject: settings.defaultProject
    property string startedAt: ""
    property var sessions: []

    function formatDuration(totalSeconds: int): string {
        const s = Math.max(0, totalSeconds)
        const h = Math.floor(s / 3600)
        const m = Math.floor((s % 3600) / 60)
        const sec = s % 60
        const mm = m < 10 ? "0" + m : String(m)
        const ss = sec < 10 ? "0" + sec : String(sec)
        return h > 0 ? (h + ":" + mm + ":" + ss) : (mm + ":" + ss)
    }

    function saveSessions() {
        if (stateFile !== "")
            FileStore.write(stateFile, JSON.stringify(sessions))
    }

    function loadSessions() {
        if (stateFile === "")
            return
        const raw = FileStore.read(stateFile)
        if (!raw)
            return
        try {
            const parsed = JSON.parse(raw)
            if (Array.isArray(parsed))
                sessions = parsed.slice(0, 50)
        } catch (_err) {
            sessions = []
        }
    }

    function start() {
        if (running)
            return
        running = true
        if (startedAt === "")
            startedAt = new Date().toISOString()
    }

    function stop() {
        if (!running && elapsedSeconds === 0)
            return
        running = false
        checkInDue = false
        if (elapsedSeconds > 0) {
            const entry = {
                project: activeProject || settings.defaultProject,
                seconds: elapsedSeconds,
                startedAt: startedAt || new Date().toISOString(),
                endedAt: new Date().toISOString()
            }
            sessions = [entry].concat(sessions).slice(0, 50)
            saveSessions()
        }
        elapsedSeconds = 0
        lastCheckInSeconds = 0
        startedAt = ""
    }

    function toggle() {
        if (running)
            stop()
        else
            start()
    }

    function reset() {
        running = false
        elapsedSeconds = 0
        lastCheckInSeconds = 0
        checkInDue = false
        startedAt = ""
    }

    function dismissCheckIn() {
        checkInDue = false
        lastCheckInSeconds = elapsedSeconds
    }

    function selectProject(name: string) {
        if (name && name.trim() !== "")
            activeProject = name.trim()
    }

    function clearSessions() {
        sessions = []
        saveSessions()
    }

    function placePopup() {
        popup.place(trackerWidget, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
            return
        }
        placePopup()
        popup.open()
    }

    implicitWidth: barRow.implicitWidth
    implicitHeight: barRow.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Time Tracker")
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()
    Component.onCompleted: loadSessions()
    Component.onDestruction: popup.hide()

    DataFolder {
        id: dataFolder
    }

    Timer {
        id: sessionTimer
        objectName: "sessionTimer"
        interval: 1000
        repeat: true
        running: trackerWidget.running
        onTriggered: {
            trackerWidget.elapsedSeconds++
            const checkSec = Math.max(1, trackerWidget.settings.checkInMinutes) * 60
            if (trackerWidget.settings.showCheckInBanner
                && (trackerWidget.elapsedSeconds - trackerWidget.lastCheckInSeconds) >= checkSec) {
                trackerWidget.checkInDue = true
            }
        }
    }

    Hotkey {
        keys: trackerWidget.settings.hotkey
        onActivated: trackerWidget.togglePopup()
    }

    Connections {
        target: trackerWidget.Window.window
        function onVisibleChanged() {
            if (!trackerWidget.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) trackerWidget.placePopup() }
        function onYChanged() { if (popup.visible) trackerWidget.placePopup() }
    }

    Row {
        id: barRow
        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            visible: trackerWidget.settings.icon !== ""
            text: trackerWidget.settings.icon
            textFormat: Text.PlainText
            color: trackerWidget.running ? trackerWidget.settings.activeColor : trackerWidget.settings.idleColor
            font.family: trackerWidget.settings.iconFont.family
            font.weight: trackerWidget.settings.iconFont.weight
            font.variableAxes: trackerWidget.settings.iconFont.variableAxes
            font.pixelSize: trackerWidget.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && !trackerWidget.bar.vertical
            text: trackerWidget.running
                ? trackerWidget.formatDuration(trackerWidget.elapsedSeconds)
                : trackerWidget.activeProject
            textFormat: Text.PlainText
            color: trackerWidget.running ? trackerWidget.settings.activeColor : trackerWidget.settings.textColor
            font: trackerWidget.settings.font
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: trackerWidget.togglePopup()
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: trackerWidget.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: trackerWidget.running
            ? qsTr("%1 - %2").arg(trackerWidget.activeProject).arg(trackerWidget.formatDuration(trackerWidget.elapsedSeconds))
            : qsTr("Time Tracker (idle)")
        x: trackerWidget.edge === "left" ? trackerWidget.width + 6
            : trackerWidget.edge === "right" ? -implicitWidth - 6 : (trackerWidget.width - implicitWidth) / 2
        y: trackerWidget.bar.vertical ? (trackerWidget.height - implicitHeight) / 2
            : trackerWidget.edge === "bottom" ? -implicitHeight - 6 : trackerWidget.height + 6
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        objectName: "popup"
        title: qsTr("Time Tracker")
        anchor: trackerWidget
        font: trackerWidget.settings.popupFont
        theme: trackerWidget.theme
        backdropItem: panel
        width: Math.min(Math.max(260, trackerWidget.settings.popupWidth), trackerWidget.Screen.width - 32)
        height: Math.min(popupContent.implicitHeight, trackerWidget.Screen.desktopAvailableHeight - 40)
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: trackerWidget.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: trackerWidget.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }
        onHeightChanged: { if (visible) trackerWidget.placePopup() }
        onWidthChanged: { if (visible) trackerWidget.placePopup() }

        Rectangle {
            id: panel
            anchors.fill: parent
            radius: trackerWidget.settings.popupRadius
            color: trackerWidget.settings.popupColor
            border.width: 1
            border.color: trackerWidget.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: trackerWidget.edge === "bottom" ? Item.Bottom : trackerWidget.edge === "left" ? Item.Left
                : trackerWidget.edge === "right" ? Item.Right : Item.Top
            clip: true

            ColumnLayout {
                id: popupContent
                width: parent.width
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 14
                    Layout.rightMargin: 10
                    Layout.topMargin: 12
                    Layout.bottomMargin: 8

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Time Tracker")
                        textFormat: Text.PlainText
                        color: trackerWidget.settings.popupTextColor
                        font: trackerWidget.settings.popupTitleFont
                    }

                    Text {
                        text: trackerWidget.running ? qsTr("Active") : qsTr("Idle")
                        textFormat: Text.PlainText
                        color: trackerWidget.running ? trackerWidget.settings.activeColor : trackerWidget.settings.idleColor
                        font: trackerWidget.settings.popupSmallFont
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: trackerWidget.settings.popupDividerColor
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: 12
                    spacing: 10

                    Rectangle {
                        Layout.fillWidth: true
                        visible: trackerWidget.settings.showCheckInBanner && trackerWidget.checkInDue
                        radius: 6
                        color: trackerWidget.settings.popupHoverColor
                        implicitHeight: bannerRow.implicitHeight + 12

                        RowLayout {
                            id: bannerRow
                            anchors.fill: parent
                            anchors.margins: 6
                            spacing: 6

                            Text {
                                Layout.fillWidth: true
                                text: qsTr("Still working on %1?").arg(trackerWidget.activeProject)
                                textFormat: Text.PlainText
                                color: trackerWidget.settings.popupTextColor
                                font: trackerWidget.settings.popupSmallFont
                            }

                            Button {
                                text: qsTr("OK")
                                leftPadding: 8
                                rightPadding: 8
                                topPadding: 3
                                bottomPadding: 3
                                onClicked: trackerWidget.dismissCheckIn()
                            }
                        }
                    }

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: trackerWidget.formatDuration(trackerWidget.elapsedSeconds)
                        textFormat: Text.PlainText
                        color: trackerWidget.running ? trackerWidget.settings.activeColor : trackerWidget.settings.popupTextColor
                        font.family: trackerWidget.settings.popupTitleFont.family
                        font.pixelSize: 28
                        font.weight: 600
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        ComboBox {
                            id: projectBox
                            Layout.fillWidth: true
                            model: trackerWidget.settings.projects
                            currentIndex: Math.max(0, trackerWidget.settings.projects.indexOf(trackerWidget.activeProject))
                            popup.popupType: Popup.Window
                            onActivated: idx => trackerWidget.selectProject(String(model[idx]))
                        }

                        Button {
                            text: trackerWidget.running ? qsTr("Stop") : qsTr("Start")
                            leftPadding: 12
                            rightPadding: 12
                            topPadding: 6
                            bottomPadding: 6
                            onClicked: trackerWidget.toggle()
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: trackerWidget.sessions.length > 0

                        Text {
                            Layout.fillWidth: true
                            text: qsTr("Recent Sessions")
                            textFormat: Text.PlainText
                            color: trackerWidget.settings.popupSecondaryTextColor
                            font: trackerWidget.settings.popupSmallFont
                        }

                        AbstractButton {
                            implicitWidth: 24
                            implicitHeight: 24
                            hoverEnabled: true
                            leftPadding: 0
                            rightPadding: 0
                            topPadding: 0
                            bottomPadding: 0
                            onClicked: trackerWidget.clearSessions()
                            contentItem: Text {
                                text: trackerWidget.settings.deleteIcon
                                textFormat: Text.PlainText
                                color: trackerWidget.settings.popupSecondaryTextColor
                                font.family: trackerWidget.settings.popupIconFont.family
                                font.weight: trackerWidget.settings.popupIconFont.weight
                                font.variableAxes: trackerWidget.settings.popupIconFont.variableAxes
                                font.pixelSize: 12
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                radius: 4
                                color: parent.hovered ? trackerWidget.settings.popupHoverColor : "transparent"
                            }
                        }
                    }

                    ListView {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(contentHeight, 160)
                        visible: trackerWidget.sessions.length > 0
                        clip: true
                        reuseItems: true
                        model: trackerWidget.sessions
                        delegate: RowLayout {
                            id: sessionRow
                            required property var modelData
                            width: ListView.view.width
                            height: 26
                            spacing: 8

                            Text {
                                Layout.fillWidth: true
                                text: String(sessionRow.modelData.project)
                                textFormat: Text.PlainText
                                color: trackerWidget.settings.popupTextColor
                                font: trackerWidget.settings.popupFont
                                elide: Text.ElideRight
                            }

                            Text {
                                text: trackerWidget.formatDuration(Number(sessionRow.modelData.seconds || 0))
                                textFormat: Text.PlainText
                                color: trackerWidget.settings.popupSecondaryTextColor
                                font: trackerWidget.settings.popupSmallFont
                            }
                        }
                    }
                }
            }
        }
    }
}
