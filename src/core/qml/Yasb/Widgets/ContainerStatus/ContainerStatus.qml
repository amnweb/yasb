pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: containerStatus

    component Settings: QtObject {
        required property Theme theme

        property string icon: "\ue977"
        property int iconSize: theme.bar.iconFont.pixelSize
        property bool showDocker: true
        property bool showWsl: true
        property bool autoPoll: false
        property int pollIntervalMs: 15000
        property bool hideWhenEmpty: false
        property bool tooltip: true
        property int popupWidth: 340
        property string popupAlignment: "center"
        property color textColor: theme.colors.text
        property color runningColor: theme.colors.success
        property color stoppedColor: theme.colors.textTertiary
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
        property color popupCardColor: theme.colors.card
        property color popupCardBorderColor: theme.colors.cardBorder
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
        property string refreshIcon: "\ue72c"
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: containerStatus.theme
    }

    readonly property string edge: bar.edge
    property var dockerContainers: []
    property var wslDistros: []
    readonly property int totalCount: dockerContainers.length + wslDistros.length
    readonly property int runningDockerCount: {
        let n = 0
        for (let i = 0; i < dockerContainers.length; i++) {
            if (dockerContainers[i].running)
                n++
        }
        return n
    }

    function parseDockerOutput(raw: string) {
        const cleaned = (raw || "").replace(/\r/g, "").trim()
        if (cleaned === "") {
            dockerContainers = []
            return
        }
        const lines = cleaned.split("\n")
        const parsed = []
        for (let i = 0; i < lines.length; i++) {
            const line = lines[i].trim()
            if (!line)
                continue
            const parts = line.split("|")
            const name = (parts[0] || "").trim()
            const status = (parts[1] || "").trim()
            const state = (parts[2] || "").trim().toLowerCase()
            if (name) {
                parsed.push({
                    name: name,
                    status: status,
                    state: state,
                    running: state === "running"
                })
            }
        }
        dockerContainers = parsed
    }

    function parseWslOutput(raw: string) {
        const cleaned = (raw || "").replace(/\u0000/g, "").replace(/\r/g, "").trim()
        if (cleaned === "") {
            wslDistros = []
            return
        }
        const lines = cleaned.split("\n")
        const parsed = []
        for (let i = 0; i < lines.length; i++) {
            const name = lines[i].trim()
            if (name)
                parsed.push({ name: name })
        }
        wslDistros = parsed
    }

    function refreshAll() {
        if (settings.showDocker)
            dockerProcess.run()
        else
            dockerContainers = []
        if (settings.showWsl)
            wslProcess.run()
        else
            wslDistros = []
    }

    function placePopup() {
        popup.place(containerStatus, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
        } else {
            refreshAll()
            placePopup()
            popup.open()
        }
    }

    visible: !settings.hideWhenEmpty || totalCount > 0
    implicitWidth: barRow.implicitWidth
    implicitHeight: barRow.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Containers: %1 Docker running, %2 WSL").arg(runningDockerCount).arg(wslDistros.length)
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()

    Component.onDestruction: popup.hide()

    Process {
        id: dockerProcess

        shell: false
        command: ["docker", "ps", "-a", "--format", "{{.Names}}|{{.Status}}|{{.State}}"]
        timeout: 8000
        onFinished: containerStatus.parseDockerOutput(output)
        onFailed: containerStatus.dockerContainers = []
    }

    Process {
        id: wslProcess

        shell: false
        command: ["wsl", "-l", "-q"]
        timeout: 8000
        onFinished: containerStatus.parseWslOutput(output)
        onFailed: containerStatus.wslDistros = []
    }

    Timer {
        interval: Math.max(5000, containerStatus.settings.pollIntervalMs)
        repeat: true
        running: containerStatus.visible && containerStatus.settings.autoPoll
        onTriggered: containerStatus.refreshAll()
    }

    Connections {
        target: containerStatus.Window.window
        function onVisibleChanged() {
            if (!containerStatus.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) containerStatus.placePopup() }
        function onYChanged() { if (popup.visible) containerStatus.placePopup() }
    }

    Connections {
        target: popup
        function onHeightChanged() { if (popup.visible) containerStatus.placePopup() }
    }

    Row {
        id: barRow

        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: containerStatus.settings.icon
            textFormat: Text.PlainText
            color: containerStatus.runningDockerCount > 0
                ? containerStatus.settings.runningColor
                : containerStatus.settings.textColor
            font.family: containerStatus.settings.iconFont.family
            font.weight: containerStatus.settings.iconFont.weight
            font.variableAxes: containerStatus.settings.iconFont.variableAxes
            font.pixelSize: containerStatus.settings.iconSize
        }

        Label {
            id: label

            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: !containerStatus.bar.vertical
            text: `${containerStatus.runningDockerCount}/${containerStatus.dockerContainers.length}`
            textFormat: Text.PlainText
            color: containerStatus.settings.textColor
            font: containerStatus.settings.font
        }
    }

    MouseArea {
        id: mouseArea

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: containerStatus.togglePopup()
    }

    ToolTip {
        popupType: Popup.Window
        visible: containerStatus.settings.tooltip && mouseArea.containsMouse && !popup.visible
        delay: 400
        text: qsTr("Docker: %1/%2 running · WSL: %3").arg(containerStatus.runningDockerCount).arg(containerStatus.dockerContainers.length).arg(containerStatus.wslDistros.length)
        x: containerStatus.edge === "left" ? containerStatus.width + containerStatus.settings.popupGap
            : containerStatus.edge === "right" ? -implicitWidth - containerStatus.settings.popupGap
            : (containerStatus.width - implicitWidth) / 2
        y: containerStatus.bar.vertical ? (containerStatus.height - implicitHeight) / 2
            : containerStatus.edge === "bottom" ? -implicitHeight - containerStatus.settings.popupGap
            : containerStatus.height + containerStatus.settings.popupGap
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        title: qsTr("Containers & WSL")
        width: containerStatus.settings.popupWidth
        height: popupContent.implicitHeight
        anchor: containerStatus
        font: containerStatus.settings.popupFont
        theme: containerStatus.theme
        backdropItem: surface
        enter: NumberAnimation {
            target: popup
            property: "reveal"
            to: 1
            duration: containerStatus.settings.popupOpenDuration
            easing.type: Easing.OutCubic
        }
        exit: NumberAnimation {
            target: popup
            property: "reveal"
            to: 0
            duration: containerStatus.settings.popupCloseDuration
            easing.type: Easing.InCubic
        }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }

        Rectangle {
            id: surface

            anchors.fill: parent
            radius: containerStatus.settings.popupRadius
            color: containerStatus.settings.popupColor
            border.width: 1
            border.color: containerStatus.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.9 + popup.reveal * 0.1
            transformOrigin: containerStatus.edge === "bottom" ? Item.Bottom
                : containerStatus.edge === "left" ? Item.Left
                : containerStatus.edge === "right" ? Item.Right : Item.Top

            ColumnLayout {
                id: popupContent

                width: parent.width
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 12
                    Layout.topMargin: 12
                    Layout.bottomMargin: 10
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Containers & WSL")
                        textFormat: Text.PlainText
                        color: containerStatus.settings.popupTextColor
                        font: containerStatus.settings.popupTitleFont
                    }

                    Item {
                        implicitWidth: 28
                        implicitHeight: 28
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Refresh")
                        Accessible.onPressAction: containerStatus.refreshAll()

                        Rectangle {
                            anchors.fill: parent
                            radius: 4
                            color: refreshArea.containsMouse ? containerStatus.settings.popupHoverColor : "transparent"
                        }

                        Text {
                            anchors.centerIn: parent
                            text: containerStatus.settings.refreshIcon
                            textFormat: Text.PlainText
                            color: containerStatus.settings.popupTextColor
                            font.family: containerStatus.settings.popupIconFont.family
                            font.weight: containerStatus.settings.popupIconFont.weight
                            font.variableAxes: containerStatus.settings.popupIconFont.variableAxes
                            font.pixelSize: 13
                        }

                        MouseArea {
                            id: refreshArea

                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: containerStatus.refreshAll()
                        }
                    }
                }

                LoadingLine {
                    Layout.fillWidth: true
                    running: dockerProcess.running || wslProcess.running
                    trackColor: containerStatus.settings.popupDividerColor
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: 12
                    spacing: 8

                    Text {
                        visible: containerStatus.settings.showDocker
                        text: qsTr("Docker (%1)").arg(containerStatus.dockerContainers.length)
                        textFormat: Text.PlainText
                        color: containerStatus.settings.popupSecondaryTextColor
                        font: containerStatus.settings.popupSmallFont
                    }

                    ListView {
                        visible: containerStatus.settings.showDocker && containerStatus.dockerContainers.length > 0
                        Layout.fillWidth: true
                        implicitHeight: Math.min(contentHeight, 160)
                        clip: true
                        reuseItems: true
                        spacing: 4
                        model: containerStatus.dockerContainers

                        delegate: Rectangle {
                            required property var modelData

                            width: ListView.view.width
                            implicitHeight: 40
                            radius: 6
                            color: containerStatus.settings.popupCardColor
                            border.width: 1
                            border.color: containerStatus.settings.popupCardBorderColor

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 8

                                Rectangle {
                                    implicitWidth: 8
                                    implicitHeight: 8
                                    radius: 4
                                    color: modelData.running
                                        ? containerStatus.settings.runningColor
                                        : containerStatus.settings.stoppedColor
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.name
                                        textFormat: Text.PlainText
                                        elide: Text.ElideRight
                                        color: containerStatus.settings.popupTextColor
                                        font: containerStatus.settings.popupFont
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.status
                                        textFormat: Text.PlainText
                                        elide: Text.ElideRight
                                        color: containerStatus.settings.popupSecondaryTextColor
                                        font: containerStatus.settings.popupSmallFont
                                    }
                                }
                            }
                        }
                    }

                    Text {
                        visible: containerStatus.settings.showDocker && containerStatus.dockerContainers.length === 0
                        text: dockerProcess.error ? dockerProcess.error : qsTr("No Docker containers found.")
                        textFormat: Text.PlainText
                        color: containerStatus.settings.popupSecondaryTextColor
                        font: containerStatus.settings.popupSmallFont
                    }

                    Rectangle {
                        visible: containerStatus.settings.showDocker && containerStatus.settings.showWsl
                        Layout.fillWidth: true
                        implicitHeight: 1
                        color: containerStatus.settings.popupDividerColor
                    }

                    Text {
                        visible: containerStatus.settings.showWsl
                        text: qsTr("WSL Distributions (%1)").arg(containerStatus.wslDistros.length)
                        textFormat: Text.PlainText
                        color: containerStatus.settings.popupSecondaryTextColor
                        font: containerStatus.settings.popupSmallFont
                    }

                    ListView {
                        visible: containerStatus.settings.showWsl && containerStatus.wslDistros.length > 0
                        Layout.fillWidth: true
                        implicitHeight: Math.min(contentHeight, 120)
                        clip: true
                        reuseItems: true
                        spacing: 4
                        model: containerStatus.wslDistros

                        delegate: Rectangle {
                            required property var modelData

                            width: ListView.view.width
                            implicitHeight: 32
                            radius: 6
                            color: containerStatus.settings.popupCardColor
                            border.width: 1
                            border.color: containerStatus.settings.popupCardBorderColor

                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                text: modelData.name
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: containerStatus.settings.popupTextColor
                                font: containerStatus.settings.popupFont
                            }
                        }
                    }

                    Text {
                        visible: containerStatus.settings.showWsl && containerStatus.wslDistros.length === 0
                        text: wslProcess.error ? wslProcess.error : qsTr("No WSL distributions found.")
                        textFormat: Text.PlainText
                        color: containerStatus.settings.popupSecondaryTextColor
                        font: containerStatus.settings.popupSmallFont
                    }
                }
            }
        }
    }
}
