pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Themes

Item {
    id: stackWidget

    component Settings: QtObject {
        required property Theme theme

        property string offlineLabel: "Komorebi Offline"
        property string noWindowLabel: ""
        property bool hideIfOffline: true
        property bool hideIfEmpty: true
        // Placeholders: {index}, {title}, {process}, {hwnd}
        property string windowLabel: "{title}"
        property string activeWindowLabel: "{title}"
        property bool zeroBasedIndex: false
        property int maxLength: 24
        property int maxLengthActive: 32
        property string maxLengthEllipsis: "..."
        property bool enableScrollSwitching: true
        property bool reverseScrollDirection: false
        property int horizontalPadding: 8
        property int verticalPadding: 4
        property int spacing: 4
        property real inactiveOpacity: 0.7
        property color activeColor: theme.colors.selected
        property color hoveredColor: theme.colors.hover
        property color textColor: theme.colors.text
        property font font
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: stackWidget.theme
    }

    readonly property QtObject model: workspaceModel
    readonly property bool vertical: bar.vertical
    readonly property bool online: workspaceModel.connected && !workspaceModel.paused
    readonly property bool hasWindows: online && workspaceModel.stackWindows.length > 0
    readonly property bool showOffline: !online && !settings.hideIfOffline && settings.offlineLabel !== ""
    readonly property bool showEmpty: online && !hasWindows && !settings.hideIfEmpty && settings.noWindowLabel !== ""
    readonly property bool shown: hasWindows || showOffline || showEmpty
    property real scrolled: 0

    function formatWindowLabel(win: var, isActive: bool): string {
        const offset = settings.zeroBasedIndex ? 0 : 1
        const template = isActive ? settings.activeWindowLabel : settings.windowLabel
        const values = {
            index: String((win?.index ?? 0) + offset),
            title: String(win?.title ?? ""),
            process: String(win?.exe ?? ""),
            hwnd: String(win?.hwnd ?? 0)
        }
        let text = template.replace(/\{(index|title|process|hwnd)\}/g, (_, key) => values[key])
        const limit = isActive ? settings.maxLengthActive : settings.maxLength
        if (limit > 0 && text.length > limit)
            text = text.slice(0, limit) + settings.maxLengthEllipsis
        return text
    }

    implicitWidth: !shown ? 0 : hasWindows ? windowsLayout.implicitWidth : statusLabel.implicitWidth
    implicitHeight: !shown ? 0 : hasWindows ? windowsLayout.implicitHeight : statusLabel.implicitHeight
    visible: shown

    KomorebiWorkspacesModel {
        id: workspaceModel
        screenName: stackWidget.bar.screenName
    }

    Label {
        id: statusLabel

        objectName: "statusLabel"
        x: Math.max(0, Math.round((parent.width - width) / 2))
        anchors.verticalCenter: parent.verticalCenter
        visible: stackWidget.showOffline || stackWidget.showEmpty
        text: stackWidget.showOffline ? stackWidget.settings.offlineLabel : stackWidget.settings.noWindowLabel
        textFormat: Text.PlainText
        color: stackWidget.settings.textColor
        font: stackWidget.settings.font
    }

    GridLayout {
        id: windowsLayout

        objectName: "windowsLayout"
        x: Math.max(0, Math.round((parent.width - width) / 2))
        anchors.verticalCenter: parent.verticalCenter
        flow: stackWidget.vertical ? GridLayout.TopToBottom : GridLayout.LeftToRight
        columnSpacing: stackWidget.settings.spacing
        rowSpacing: stackWidget.settings.spacing
        visible: stackWidget.hasWindows

        Repeater {
            model: workspaceModel.stackWindows

            delegate: AbstractButton {
                id: winButton

                required property var modelData
                readonly property bool active: modelData.index === workspaceModel.activeStackIndex

                objectName: "stackWindow-" + modelData.index
                Layout.alignment: Qt.AlignCenter
                leftPadding: stackWidget.settings.horizontalPadding
                rightPadding: stackWidget.settings.horizontalPadding
                topPadding: stackWidget.settings.verticalPadding
                bottomPadding: stackWidget.settings.verticalPadding
                hoverEnabled: true
                Accessible.role: Accessible.Button
                Accessible.name: stackWidget.formatWindowLabel(modelData, active)
                onClicked: workspaceModel.focusStackWindow(winButton.modelData.index)

                HoverHandler {
                    cursorShape: Qt.PointingHandCursor
                }

                background: Rectangle {
                    radius: 4
                    visible: winButton.active || winButton.hovered
                    color: winButton.active ? stackWidget.settings.activeColor : stackWidget.settings.hoveredColor
                }

                contentItem: Label {
                    objectName: "windowLabel"
                    text: stackWidget.vertical
                        ? String(winButton.modelData.index + (stackWidget.settings.zeroBasedIndex ? 0 : 1))
                        : stackWidget.formatWindowLabel(winButton.modelData, winButton.active)
                    textFormat: Text.PlainText
                    color: stackWidget.settings.textColor
                    font: stackWidget.settings.font
                    opacity: winButton.active ? 1 : stackWidget.settings.inactiveOpacity
                }
            }
        }
    }

    WheelHandler {
        enabled: stackWidget.settings.enableScrollSwitching && stackWidget.hasWindows && workspaceModel.stackWindows.length > 1
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: event => {
            stackWidget.scrolled += event.angleDelta.y || event.angleDelta.x
            if (Math.abs(stackWidget.scrolled) < 120)
                return
            const delta = stackWidget.settings.reverseScrollDirection ? -stackWidget.scrolled : stackWidget.scrolled
            stackWidget.scrolled = 0
            workspaceModel.cycleStack(delta > 0 ? -1 : 1)
        }
    }
}
