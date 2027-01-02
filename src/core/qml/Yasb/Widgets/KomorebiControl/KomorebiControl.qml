pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: controlWidget

    component Settings: QtObject {
        required property Theme theme

        property string icon: "\uecb3"
        property string label: ""
        property int iconSize: theme.bar.iconFont.pixelSize
        property string komorebicPath: "komorebic.exe"
        property string configPath: ""
        property bool runWhkd: false
        property bool runAhk: false
        property bool runMasir: false
        property bool showVersion: true
        property int commandTimeout: 5000
        property int horizontalPadding: 8
        property int verticalPadding: 4
        property int spacing: 6
        property int popupWidth: 268
        property string popupAlignment: "center"
        property color textColor: theme.colors.text
        property color accentColor: theme.colors.accent
        property color hoveredColor: theme.colors.hover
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
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
        property int popupIconSize: 14
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: controlWidget.theme
    }

    readonly property QtObject model: workspaceModel
    readonly property bool vertical: bar.vertical
    readonly property string edge: bar.edge
    readonly property bool connected: workspaceModel.connected
    readonly property bool paused: workspaceModel.paused
    readonly property bool busy: actionProc.running || reloadStartProc.running || pendingReload
    property string versionText: ""
    property string statusMessage: ""
    property bool pendingReload: false

    readonly property string stateLabel: !connected ? qsTr("Offline") : paused ? qsTr("Paused") : qsTr("Running")

    function buildCommand(action: string, includeConfig: bool): var {
        const args = [settings.komorebicPath, action]
        if (settings.runWhkd)
            args.push("--whkd")
        if (settings.runAhk)
            args.push("--ahk")
        if (settings.runMasir)
            args.push("--masir")
        if (includeConfig && settings.configPath !== "")
            args.push("--config=" + settings.configPath)
        return args
    }

    function checkVersion() {
        if (versionProc.running || settings.komorebicPath === "")
            return
        versionProc.command = [settings.komorebicPath, "--version"]
        versionProc.run()
    }

    function startKomorebi() {
        if (busy || connected)
            return
        statusMessage = qsTr("Starting...")
        actionProc.command = buildCommand("start", true)
        actionProc.run()
    }

    function stopKomorebi() {
        if (busy || !connected)
            return
        statusMessage = qsTr("Stopping...")
        actionProc.command = buildCommand("stop", false)
        actionProc.run()
    }

    function reloadKomorebi() {
        if (busy || !connected)
            return
        statusMessage = qsTr("Reloading...")
        pendingReload = true
        actionProc.command = buildCommand("stop", false)
        actionProc.run()
    }

    function placePopup() {
        popup.place(controlWidget, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
        } else {
            if (versionText === "" && settings.showVersion)
                checkVersion()
            placePopup()
            popup.open()
        }
    }

    implicitWidth: trigger.implicitWidth
    implicitHeight: trigger.implicitHeight
    Component.onDestruction: popup.hide()

    KomorebiWorkspacesModel {
        id: workspaceModel
        screenName: controlWidget.bar.screenName
    }

    Process {
        id: versionProc

        objectName: "versionProc"
        shell: false
        format: "text"
        timeout: 2000
        onFinished: code => {
            if (code !== 0)
                return
            const firstLine = String(versionProc.output ?? "").trim().split("\n")[0]
            const match = firstLine.match(/komorebic\s+(\d+\.\d+\.\d+)/)
            if (match)
                controlWidget.versionText = "komorebi v" + match[1]
        }
    }

    Process {
        id: actionProc

        objectName: "actionProc"
        shell: false
        format: "text"
        timeout: controlWidget.settings.commandTimeout
        onFinished: {
            if (controlWidget.pendingReload) {
                controlWidget.pendingReload = false
                reloadStartProc.command = controlWidget.buildCommand("start", true)
                reloadStartProc.run()
            } else {
                controlWidget.statusMessage = ""
            }
        }
        onFailed: err => {
            controlWidget.pendingReload = false
            controlWidget.statusMessage = err
        }
    }

    Process {
        id: reloadStartProc

        objectName: "reloadStartProc"
        shell: false
        format: "text"
        timeout: controlWidget.settings.commandTimeout
        onFinished: controlWidget.statusMessage = ""
        onFailed: err => controlWidget.statusMessage = err
    }

    Connections {
        target: controlWidget.Window.window
        function onVisibleChanged() { if (!controlWidget.Window.window?.visible) popup.hide() }
        function onXChanged() { if (popup.visible) controlWidget.placePopup() }
        function onYChanged() { if (popup.visible) controlWidget.placePopup() }
    }

    AbstractButton {
        id: trigger

        objectName: "controlButton"
        x: Math.max(0, Math.round((parent.width - width) / 2))
        anchors.verticalCenter: parent.verticalCenter
        hoverEnabled: true
        leftPadding: controlWidget.settings.horizontalPadding
        rightPadding: controlWidget.settings.horizontalPadding
        topPadding: controlWidget.settings.verticalPadding
        bottomPadding: controlWidget.settings.verticalPadding
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Komorebi control")
        onClicked: controlWidget.togglePopup()

        HoverHandler {
            cursorShape: Qt.PointingHandCursor
        }

        background: Rectangle {
            radius: 4
            visible: trigger.hovered
            color: controlWidget.settings.hoveredColor
        }

        contentItem: Row {
            spacing: controlWidget.settings.spacing

            Text {
                objectName: "controlIcon"
                anchors.verticalCenter: parent.verticalCenter
                visible: text !== ""
                text: controlWidget.settings.icon
                textFormat: Text.PlainText
                color: controlWidget.connected ? controlWidget.settings.textColor : controlWidget.settings.popupSecondaryTextColor
                font.family: controlWidget.settings.iconFont.family
                font.weight: controlWidget.settings.iconFont.weight
                font.variableAxes: controlWidget.settings.iconFont.variableAxes
                font.pixelSize: controlWidget.settings.iconSize
            }

            Label {
                objectName: "controlLabel"
                anchors.verticalCenter: parent.verticalCenter
                visible: (!controlWidget.vertical || controlWidget.settings.icon === "") && text !== ""
                text: controlWidget.settings.label
                textFormat: Text.PlainText
                color: controlWidget.settings.textColor
                font: controlWidget.settings.font
            }
        }
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        objectName: "controlPopup"
        title: qsTr("Komorebi")
        anchor: controlWidget
        font: controlWidget.settings.popupFont
        theme: controlWidget.theme
        backdropItem: panel
        width: Math.min(Math.max(220, controlWidget.settings.popupWidth), controlWidget.Screen.width - 32)
        height: Math.min(popupContent.implicitHeight, controlWidget.Screen.desktopAvailableHeight - 40)
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: controlWidget.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: controlWidget.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: { if (!visible) reveal = 0 }
        onHeightChanged: { if (visible) controlWidget.placePopup() }
        onWidthChanged: { if (visible) controlWidget.placePopup() }

        Rectangle {
            id: panel

            anchors.fill: parent
            radius: controlWidget.settings.popupRadius
            color: controlWidget.settings.popupColor
            border.width: 1
            border.color: controlWidget.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.9 + popup.reveal * 0.1
            transformOrigin: controlWidget.edge === "bottom" ? Item.Bottom
                : controlWidget.edge === "left" ? Item.Left
                : controlWidget.edge === "right" ? Item.Right : Item.Top
            clip: true

            component PopupText: Text {
                color: controlWidget.settings.popupTextColor
                font: controlWidget.settings.popupFont
                textFormat: Text.PlainText
            }

            ColumnLayout {
                id: popupContent

                anchors.fill: parent
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 14
                    Layout.rightMargin: 14
                    Layout.topMargin: 12
                    Layout.bottomMargin: 8
                    spacing: 8

                    PopupText {
                        Layout.fillWidth: true
                        text: qsTr("Komorebi")
                        font: controlWidget.settings.popupTitleFont
                    }

                    PopupText {
                        objectName: "stateText"
                        text: controlWidget.stateLabel
                        font: controlWidget.settings.popupSmallFont
                        color: controlWidget.connected ? controlWidget.settings.accentColor : controlWidget.settings.popupSecondaryTextColor
                    }
                }

                PopupText {
                    objectName: "versionText"
                    Layout.fillWidth: true
                    Layout.leftMargin: 14
                    Layout.rightMargin: 14
                    Layout.bottomMargin: 10
                    visible: (controlWidget.settings.showVersion && controlWidget.versionText !== "") || controlWidget.statusMessage !== ""
                    text: controlWidget.statusMessage !== "" ? controlWidget.statusMessage : controlWidget.versionText
                    font: controlWidget.settings.popupSmallFont
                    color: controlWidget.settings.popupSecondaryTextColor
                    wrapMode: Text.Wrap
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: controlWidget.settings.popupDividerColor
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 10
                    spacing: 8

                    Button {
                        objectName: "startButton"
                        Layout.fillWidth: true
                        leftPadding: 10
                        rightPadding: 10
                        topPadding: 6
                        bottomPadding: 6
                        text: qsTr("Start")
                        highlighted: !controlWidget.connected
                        enabled: !controlWidget.busy && !controlWidget.connected
                        onClicked: controlWidget.startKomorebi()
                    }

                    Button {
                        objectName: "stopButton"
                        Layout.fillWidth: true
                        leftPadding: 10
                        rightPadding: 10
                        topPadding: 6
                        bottomPadding: 6
                        text: qsTr("Stop")
                        enabled: !controlWidget.busy && controlWidget.connected
                        onClicked: controlWidget.stopKomorebi()
                    }

                    Button {
                        objectName: "reloadButton"
                        Layout.fillWidth: true
                        leftPadding: 10
                        rightPadding: 10
                        topPadding: 6
                        bottomPadding: 6
                        text: qsTr("Reload")
                        enabled: !controlWidget.busy && controlWidget.connected
                        onClicked: controlWidget.reloadKomorebi()
                    }
                }
            }
        }
    }
}
