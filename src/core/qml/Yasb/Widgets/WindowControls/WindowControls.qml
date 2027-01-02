pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Themes

Item {
    id: windowControls

    component Settings: QtObject {
        required property Theme theme

        property bool hideEmpty: true
        property bool showAppName: false
        property string appNamePosition: "left"
        property list<string> buttons: ["minimize", "maximize", "close"]
        property string minimizeIcon: "\ue921"
        property string maximizeIcon: "\ue922"
        property string restoreIcon: "\ue923"
        property string closeIcon: "\ue8bb"
        property int iconSize: theme.bar.iconFont.pixelSize
        property bool monitorExclusive: true
        property bool tooltip: true
        property int spacing: 4
        property int buttonSize: 24
        property color textColor: theme.colors.text
        property color hoverColor: theme.colors.hover
        property color closeHoverColor: theme.colors.critical
        property font font
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: windowControls.theme
    }

    readonly property bool dark: theme.dark
    readonly property string edge: bar.edge
    readonly property bool shown: controls.hasWindow || !settings.hideEmpty

    implicitWidth: shown ? layout.implicitWidth : 0
    implicitHeight: shown ? layout.implicitHeight : 0
    visible: shown

    readonly property QtObject controls: windowControls.bar.context.createService("WindowControls", windowControls)
    Binding { target: windowControls.controls; property: "screenName"; value: windowControls.bar.screenName }
    Binding { target: windowControls.controls; property: "monitorExclusive"; value: windowControls.settings.monitorExclusive }

    function iconFor(action: string): string {
        if (action === "minimize")
            return settings.minimizeIcon
        if (action === "maximize")
            return controls.maximized ? settings.restoreIcon : settings.maximizeIcon
        if (action === "restore")
            return settings.restoreIcon
        if (action === "close")
            return settings.closeIcon
        return ""
    }

    function labelFor(action: string): string {
        if (action === "minimize")
            return qsTr("Minimize")
        if (action === "maximize")
            return controls.maximized ? qsTr("Restore") : qsTr("Maximize")
        if (action === "restore")
            return qsTr("Restore")
        if (action === "close")
            return qsTr("Close")
        return action
    }

    function runAction(action: string) {
        if (action === "minimize")
            controls.minimize()
        else if (action === "maximize")
            controls.maximize()
        else if (action === "restore")
            controls.restore()
        else if (action === "close")
            controls.close()
    }

    component AppNameText: Label {
        property bool rightSide: false
        readonly property bool active: windowControls.settings.showAppName
            && !windowControls.bar.vertical
            && (rightSide ? windowControls.settings.appNamePosition === "right"
                          : windowControls.settings.appNamePosition !== "right")

        objectName: "appName"
        Layout.alignment: Qt.AlignVCenter
        visible: active && controls.appName !== ""
        text: active ? controls.appName : ""
        textFormat: Text.PlainText
        color: windowControls.settings.textColor
        font: windowControls.settings.font
    }

    GridLayout {
        id: layout

        x: Math.max(0, Math.round((parent.width - width) / 2))
        anchors.verticalCenter: parent.verticalCenter
        flow: windowControls.bar.vertical ? GridLayout.TopToBottom : GridLayout.LeftToRight
        columnSpacing: windowControls.settings.spacing
        rowSpacing: windowControls.settings.spacing

        AppNameText {
            rightSide: false
        }

        Repeater {
            model: windowControls.settings.buttons

            delegate: Rectangle {
                id: button

                required property string modelData
                readonly property string iconText: windowControls.iconFor(modelData)

                function trigger() {
                    windowControls.runAction(modelData)
                }

                objectName: "btn-" + modelData
                Layout.alignment: Qt.AlignCenter
                implicitWidth: windowControls.settings.buttonSize
                implicitHeight: windowControls.settings.buttonSize
                radius: 4
                enabled: controls.hasWindow
                opacity: controls.hasWindow ? 1 : 0.4
                color: buttonArea.containsMouse
                    ? (modelData === "close" ? windowControls.settings.closeHoverColor : windowControls.settings.hoverColor)
                    : "transparent"
                Accessible.role: Accessible.Button
                Accessible.name: windowControls.labelFor(modelData)
                Accessible.onPressAction: button.trigger()
                ToolTip.visible: windowControls.settings.tooltip && buttonArea.containsMouse && controls.hasWindow
                ToolTip.delay: 400
                ToolTip.text: windowControls.labelFor(modelData)

                Text {
                    anchors.centerIn: parent
                    text: button.iconText
                    color: button.modelData === "close" && buttonArea.containsMouse ? "#ffffff" : windowControls.settings.textColor
                    font.family: windowControls.settings.iconFont.family
                    font.weight: windowControls.settings.iconFont.weight
                    font.variableAxes: windowControls.settings.iconFont.variableAxes
                    font.pixelSize: windowControls.settings.iconSize
                }

                MouseArea {
                    id: buttonArea

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: controls.hasWindow ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: button.trigger()
                }
            }
        }

        AppNameText {
            rightSide: true
        }
    }
}
