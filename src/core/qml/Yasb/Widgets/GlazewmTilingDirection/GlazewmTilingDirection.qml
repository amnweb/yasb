import QtQuick
import QtQuick.Controls
import Yasb
import Yasb.Bar
import Yasb.Themes

Item {
    id: glazewmTilingDirection

    component Settings: QtObject {
        required property Theme theme

        property string serverUri: "ws://localhost:6123"
        property string horizontalIcon: "\ue8a9"
        property string verticalIcon: "\ue8a8"
        property string horizontalLabel: ""
        property string verticalLabel: ""
        property bool hideIfOffline: true
        property string offlineLabel: ""
        property bool tooltip: true
        property int iconSize: theme.bar.iconFont.pixelSize
        property color textColor: theme.colors.text
        property font font
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: glazewmTilingDirection.theme
    }

    readonly property bool dark: theme.dark
    readonly property string edge: bar.edge
    readonly property bool connected: tiling.connected
    readonly property string direction: tiling.direction
    readonly property bool shown: connected
        ? direction !== ""
        : (!settings.hideIfOffline && settings.offlineLabel !== "")

    readonly property string currentIcon: direction === "vertical" ? settings.verticalIcon
        : direction === "horizontal" ? settings.horizontalIcon : ""
    readonly property string currentLabel: {
        if (!connected)
            return settings.offlineLabel
        if (direction === "vertical")
            return settings.verticalLabel
        if (direction === "horizontal")
            return settings.horizontalLabel
        return ""
    }

    function toggleDirection() {
        tiling.toggleTilingDirection()
    }

    implicitWidth: shown ? row.implicitWidth : 0
    implicitHeight: shown ? row.implicitHeight : 0
    visible: shown
    activeFocusOnTab: shown
    Accessible.role: Accessible.Button
    Accessible.name: direction ? qsTr("Tiling direction: %1").arg(direction) : qsTr("GlazeWM Tiling Direction")
    Accessible.onPressAction: toggleDirection()
    Keys.onReturnPressed: toggleDirection()
    Keys.onSpacePressed: toggleDirection()

    GlazewmTiling {
        id: tiling

        serverUri: glazewmTilingDirection.settings.serverUri
    }

    Row {
        id: row

        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 4

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== ""
            text: glazewmTilingDirection.currentIcon
            color: glazewmTilingDirection.settings.textColor
            font.family: glazewmTilingDirection.settings.iconFont.family
            font.weight: glazewmTilingDirection.settings.iconFont.weight
            font.variableAxes: glazewmTilingDirection.settings.iconFont.variableAxes
            font.pixelSize: glazewmTilingDirection.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && !glazewmTilingDirection.bar.vertical
            text: glazewmTilingDirection.currentLabel
            textFormat: Text.PlainText
            color: glazewmTilingDirection.settings.textColor
            font: glazewmTilingDirection.settings.font
        }
    }

    MouseArea {
        id: area

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: glazewmTilingDirection.connected ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: glazewmTilingDirection.toggleDirection()
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: glazewmTilingDirection.settings.tooltip && area.containsMouse && glazewmTilingDirection.shown
        delay: 400
        text: glazewmTilingDirection.direction === "vertical" ? qsTr("Tiling: Vertical")
            : glazewmTilingDirection.direction === "horizontal" ? qsTr("Tiling: Horizontal")
            : qsTr("GlazeWM Offline")
        x: glazewmTilingDirection.edge === "left" ? glazewmTilingDirection.width + 6 : glazewmTilingDirection.edge === "right" ? -implicitWidth - 6 : (glazewmTilingDirection.width - implicitWidth) / 2
        y: glazewmTilingDirection.bar.vertical ? (glazewmTilingDirection.height - implicitHeight) / 2 : glazewmTilingDirection.edge === "bottom" ? -implicitHeight - 6 : glazewmTilingDirection.height + 6
    }
}
