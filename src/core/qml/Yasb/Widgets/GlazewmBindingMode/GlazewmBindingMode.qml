import QtQuick
import QtQuick.Controls
import Yasb
import Yasb.Bar
import Yasb.Themes

Item {
    id: glazewmBindingMode

    component Settings: QtObject {
        required property Theme theme

        property string serverUri: "ws://localhost:6123"
        property string label: "{binding_mode}"
        property string alternateLabel: "{binding_mode}"
        property bool hideIfNoActive: true
        property bool hideIfOffline: true
        property string labelIfNoActive: ""
        property string offlineLabel: ""
        property string defaultIcon: "\uf11c"
        property var icons: ({ none: "\uf11c", resize: "\uf065", pause: "\uf04c" })
        property list<string> bindingModesToCycleThrough: []
        property bool tooltip: true
        property int iconSize: theme.bar.iconFont.pixelSize
        property color textColor: theme.colors.text
        property color activeColor: theme.colors.accent
        property font font
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: glazewmBindingMode.theme
    }

    readonly property bool dark: theme.dark
    readonly property string edge: bar.edge
    readonly property bool connected: bindingModes.connected
    readonly property bool active: bindingModes.active
    readonly property bool shown: connected
        ? (active || !settings.hideIfNoActive)
        : (!settings.hideIfOffline && settings.offlineLabel !== "")

    property bool showAlternate: false
    property int cycleIndex: 0

    readonly property string currentIcon: {
        const key = bindingModes.name || "none"
        const icons = settings.icons
        const mapped = icons ? icons[key] : undefined
        return mapped !== undefined ? mapped : settings.defaultIcon
    }
    readonly property string currentLabel: {
        if (!connected)
            return settings.offlineLabel
        const modeText = bindingModes.displayName || settings.labelIfNoActive
        const template = showAlternate ? settings.alternateLabel : settings.label
        return template
            .replace(/\{binding_mode\}/g, modeText)
            .replace(/\{display_name\}/g, bindingModes.displayName)
            .replace(/\{name\}/g, bindingModes.name)
            .replace(/\{icon\}/g, "")
            .trim()
    }

    function disableBindingMode() {
        bindingModes.disableBindingMode()
    }

    function cycleBindingMode(step: int) {
        const modes = settings.bindingModesToCycleThrough
        if (!connected || !modes || modes.length === 0)
            return
        const currentIdx = modes.indexOf(bindingModes.name)
        const base = currentIdx >= 0 ? currentIdx : cycleIndex
        const next = ((base + step) % modes.length + modes.length) % modes.length
        cycleIndex = next
        bindingModes.enableBindingMode(modes[next])
    }

    function activate() {
        if (active)
            disableBindingMode()
        else
            cycleBindingMode(1)
    }

    function toggleLabel() {
        showAlternate = !showAlternate
    }

    implicitWidth: shown ? row.implicitWidth : 0
    implicitHeight: shown ? row.implicitHeight : 0
    visible: shown
    activeFocusOnTab: shown
    Accessible.role: Accessible.Button
    Accessible.name: currentLabel || qsTr("GlazeWM Binding Mode")
    Accessible.onPressAction: activate()
    Keys.onReturnPressed: activate()
    Keys.onSpacePressed: activate()

    GlazewmBindingModes {
        id: bindingModes

        serverUri: glazewmBindingMode.settings.serverUri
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
            text: glazewmBindingMode.currentIcon
            color: glazewmBindingMode.active ? glazewmBindingMode.settings.activeColor : glazewmBindingMode.settings.textColor
            font.family: glazewmBindingMode.settings.iconFont.family
            font.weight: glazewmBindingMode.settings.iconFont.weight
            font.variableAxes: glazewmBindingMode.settings.iconFont.variableAxes
            font.pixelSize: glazewmBindingMode.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && !glazewmBindingMode.bar.vertical
            text: glazewmBindingMode.currentLabel
            textFormat: Text.PlainText
            color: glazewmBindingMode.active ? glazewmBindingMode.settings.activeColor : glazewmBindingMode.settings.textColor
            font: glazewmBindingMode.settings.font
        }
    }

    MouseArea {
        id: area

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: glazewmBindingMode.connected ? Qt.PointingHandCursor : Qt.ArrowCursor
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            if (mouse.button === Qt.LeftButton)
                glazewmBindingMode.activate()
            else
                glazewmBindingMode.toggleLabel()
        }
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: glazewmBindingMode.settings.tooltip && area.containsMouse && glazewmBindingMode.shown
        delay: 400
        text: !glazewmBindingMode.connected
            ? qsTr("GlazeWM Offline")
            : glazewmBindingMode.active
                ? qsTr("Binding mode: %1").arg(bindingModes.displayName)
                : qsTr("No active binding mode")
        x: glazewmBindingMode.edge === "left" ? glazewmBindingMode.width + 6 : glazewmBindingMode.edge === "right" ? -implicitWidth - 6 : (glazewmBindingMode.width - implicitWidth) / 2
        y: glazewmBindingMode.bar.vertical ? (glazewmBindingMode.height - implicitHeight) / 2 : glazewmBindingMode.edge === "bottom" ? -implicitHeight - 6 : glazewmBindingMode.height + 6
    }
}
