pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import Yasb
import Yasb.Bar
import Yasb.Themes

Item {
    id: applications

    component Settings: QtObject {
        required property Theme theme

        // List of app entries: [{ icon: "\ue70f", label: "Editor", command: "notepad.exe" }]
        property var apps: []
        property int spacing: 4
        property int iconSize: theme.bar.iconFont.pixelSize
        property int imageIconSize: 16
        property bool tooltip: true
        property color textColor: theme.colors.text
        property color hoverColor: theme.colors.hover
        property color pressedColor: theme.colors.pressed
        property real radius: 4
        property font font
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: applications.theme
    }

    function isImageIcon(icon: string): bool {
        if (!icon)
            return false
        if (icon.startsWith("file:") || icon.indexOf("/") !== -1 || icon.indexOf("\\") !== -1)
            return true
        return /\.(png|svg|jpe?g|ico|webp|bmp|gif)$/i.test(icon)
    }

    function iconUrl(icon: string): string {
        if (icon.startsWith("file:") || icon.startsWith("qrc:"))
            return icon
        const normalized = icon.replace(/\\/g, "/")
        if (/^[A-Za-z]:\//.test(normalized))
            return "file:///" + normalized
        return "file://" + normalized
    }

    implicitWidth: grid.implicitWidth
    implicitHeight: grid.implicitHeight

    Grid {
        id: grid

        columns: applications.bar.vertical ? 1 : Math.max(1, repeater.count)
        spacing: applications.settings.spacing
        height: applications.bar.vertical ? implicitHeight : parent.height
        width: applications.bar.vertical ? parent.width : implicitWidth

        Repeater {
            id: repeater

            model: applications.settings.apps

            delegate: Item {
                id: appDelegate

                required property var modelData
                readonly property string appIcon: String(modelData?.icon ?? "")
                readonly property string appLabel: String(modelData?.label ?? "")
                readonly property var appCommand: modelData?.command ?? ""
                readonly property string appDirectory: String(modelData?.workingDirectory ?? "")
                readonly property bool useImage: applications.isImageIcon(appIcon)

                objectName: "appButton"
                visible: (Array.isArray(appCommand) ? appCommand.length > 0 : String(appCommand).trim() !== "") && (appIcon !== "" || appLabel !== "")
                implicitWidth: Math.max(24, contentRow.implicitWidth + 8)
                implicitHeight: Math.max(24, contentRow.implicitHeight + 6)
                height: applications.bar.vertical ? implicitHeight : grid.height
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: appLabel !== "" ? appLabel : (Array.isArray(appCommand) ? appCommand.join(" ") : String(appCommand))
                Accessible.onPressAction: launcher.start()
                Keys.onReturnPressed: launcher.start()
                Keys.onSpacePressed: launcher.start()

                Process {
                    id: launcher

                    command: appDelegate.appCommand
                    workingDirectory: appDelegate.appDirectory
                }

                Rectangle {
                    anchors.fill: parent
                    radius: applications.settings.radius
                    color: mouseArea.pressed ? applications.settings.pressedColor
                        : mouseArea.containsMouse ? applications.settings.hoverColor : "transparent"
                }

                Row {
                    id: contentRow

                    anchors.centerIn: parent
                    spacing: 4

                    Image {
                        objectName: "appImage"
                        anchors.verticalCenter: parent.verticalCenter
                        visible: appDelegate.useImage
                        source: appDelegate.useImage ? applications.iconUrl(appDelegate.appIcon) : ""
                        width: applications.settings.imageIconSize
                        height: applications.settings.imageIconSize
                        sourceSize.width: applications.settings.imageIconSize
                        sourceSize.height: applications.settings.imageIconSize
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        smooth: true
                    }

                    Text {
                        objectName: "appIcon"
                        anchors.verticalCenter: parent.verticalCenter
                        visible: !appDelegate.useImage && appDelegate.appIcon !== ""
                        text: appDelegate.appIcon
                        textFormat: Text.PlainText
                        color: applications.settings.textColor
                        font.family: applications.settings.iconFont.family
                        font.weight: applications.settings.iconFont.weight
                        font.variableAxes: applications.settings.iconFont.variableAxes
                        font.pixelSize: applications.settings.iconSize
                    }

                    Label {
                        objectName: "appLabel"
                        anchors.verticalCenter: parent.verticalCenter
                        visible: appDelegate.appLabel !== "" && !applications.bar.vertical
                        text: appDelegate.appLabel
                        textFormat: Text.PlainText
                        color: applications.settings.textColor
                        font: applications.settings.font
                    }
                }

                MouseArea {
                    id: mouseArea

                    objectName: "appMouseArea"
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: launcher.start()
                }

                ToolTip {
                    objectName: "tooltip"
                    popupType: Popup.Window
                    visible: applications.settings.tooltip && mouseArea.containsMouse && appDelegate.appLabel !== ""
                    delay: 400
                    text: appDelegate.appLabel
                    x: applications.bar.edge === "left" ? appDelegate.width + 6
                        : applications.bar.edge === "right" ? -implicitWidth - 6
                        : (appDelegate.width - implicitWidth) / 2
                    y: applications.bar.vertical ? (appDelegate.height - implicitHeight) / 2
                        : applications.bar.edge === "bottom" ? -implicitHeight - 6 : appDelegate.height + 6
                }
            }
        }
    }
}
