import QtQuick
import QtQuick.Controls
import Yasb
import Yasb.Bar
import Yasb.Themes

Item {
    id: custom

    component Settings: QtObject {
        required property Theme theme

        property var command: ""
        property bool shell: true
        property string workingDirectory: ""
        property int interval: 0
        property bool active: true
        property int timeout: 0
        property string format: "text"
        property string encoding: ""
        property bool runOnce: true
        property string label: "{text}"
        property string alternateLabel: ""
        property string placeholder: ""
        property bool hideEmpty: false
        property int maxLength: 0
        property string ellipsis: "..."
        property string icon: ""
        property int iconSize: theme.bar.iconFont.pixelSize
        property bool tooltip: true
        property string tooltipLabel: ""
        // Click actions: "run", "exec", "toggle", or "none"
        property string leftClickAction: "run"
        property string rightClickAction: "toggle"
        property string middleClickAction: "none"
        property var clickCommand: ""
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
        theme: custom.theme
    }

    readonly property bool dark: theme.dark
    readonly property string edge: bar.edge
    property bool showAlternate: false

    readonly property string activeTemplate: showAlternate && settings.alternateLabel !== "" ? settings.alternateLabel : settings.label
    readonly property string rawText: runner.output !== undefined && runner.output !== null ? String(runner.output) : ""
    readonly property bool hasData: runner.data !== undefined && runner.data !== null
    readonly property string displayText: {
        if (rawText === "" && !hasData)
            return settings.hideEmpty ? "" : settings.placeholder
        return truncate(formatTemplate(activeTemplate))
    }
    readonly property string tooltipText: {
        if (settings.tooltipLabel !== "")
            return formatTemplate(settings.tooltipLabel)
        if (runner.error !== "")
            return runner.error
        if (hasData)
            return typeof runner.data === "object" ? JSON.stringify(runner.data, null, 2) : String(runner.data)
        return rawText
    }
    readonly property bool shown: !settings.hideEmpty || rawText !== "" || hasData

    function hasCommand(cmd: var): bool {
        return Array.isArray(cmd) ? cmd.length > 0 : Boolean(cmd)
    }

    function resolveDataPath(path: string): string {
        let current = runner.data
        const parts = path.replace(/\[['"]?([^'"\]]+)['"]?\]/g, ".$1").split(".").filter(p => p.length > 0)
        for (const part of parts) {
            if (current === null || current === undefined || typeof current !== "object")
                return ""
            if (!Object.prototype.hasOwnProperty.call(current, part))
                return ""
            current = current[part]
        }
        if (current === null || current === undefined)
            return ""
        return typeof current === "object" ? JSON.stringify(current) : String(current)
    }

    function formatTemplate(template: string): string {
        if (!template)
            return ""
        return template.replace(/\{([^}]+)\}/g, (match, token) => {
            if (token === "text")
                return rawText
            if (token === "data")
                return hasData ? (typeof runner.data === "object" ? JSON.stringify(runner.data) : String(runner.data)) : rawText
            if (token.startsWith("data."))
                return resolveDataPath(token.slice(5))
            if (token.startsWith("data["))
                return resolveDataPath(token.slice(4))
            if (token === "error")
                return runner.error
            if (token === "exitCode")
                return String(runner.exitCode)
            return match
        })
    }

    function truncate(value: string): string {
        if (settings.maxLength > 0 && value.length > settings.maxLength)
            return value.slice(0, settings.maxLength) + settings.ellipsis
        return value
    }

    function run() {
        runner.run()
    }

    function exec() {
        if (hasCommand(settings.clickCommand))
            execRunner.start()
    }

    function toggleLabel() {
        showAlternate = !showAlternate
    }

    function handleAction(action: string) {
        if (action === "run")
            run()
        else if (action === "exec")
            exec()
        else if (action === "toggle")
            toggleLabel()
    }

    implicitWidth: shown ? row.implicitWidth : 0
    implicitHeight: shown ? row.implicitHeight : 0
    visible: shown
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: displayText || qsTr("Custom")
    Accessible.onPressAction: handleAction(settings.leftClickAction)
    Keys.onReturnPressed: handleAction(settings.leftClickAction)
    Keys.onSpacePressed: handleAction(settings.leftClickAction)

    Component.onCompleted: {
        if (settings.runOnce && settings.active && settings.interval <= 0 && hasCommand(settings.command))
            runner.run()
    }

    Process {
        id: runner

        command: custom.settings.command
        shell: custom.settings.shell
        workingDirectory: custom.settings.workingDirectory
        interval: custom.settings.interval
        active: custom.settings.active && (!custom.Window.window || custom.Window.window.visible)
        timeout: custom.settings.timeout
        format: custom.settings.format
        encoding: custom.settings.encoding
    }

    Process {
        id: execRunner

        command: custom.settings.clickCommand
        shell: custom.settings.shell
        workingDirectory: custom.settings.workingDirectory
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
            text: custom.settings.icon
            color: custom.settings.textColor
            font.family: custom.settings.iconFont.family
            font.weight: custom.settings.iconFont.weight
            font.variableAxes: custom.settings.iconFont.variableAxes
            font.pixelSize: custom.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && !custom.bar.vertical
            text: custom.displayText
            textFormat: Text.PlainText
            color: custom.settings.textColor
            font: custom.settings.font
        }
    }

    MouseArea {
        id: area

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: custom.settings.leftClickAction !== "none" ? Qt.PointingHandCursor : Qt.ArrowCursor
        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
        onClicked: mouse => {
            if (mouse.button === Qt.LeftButton)
                custom.handleAction(custom.settings.leftClickAction)
            else if (mouse.button === Qt.RightButton)
                custom.handleAction(custom.settings.rightClickAction)
            else if (mouse.button === Qt.MiddleButton)
                custom.handleAction(custom.settings.middleClickAction)
        }
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: custom.settings.tooltip && area.containsMouse && custom.tooltipText !== ""
        delay: 400
        text: custom.tooltipText
        x: custom.edge === "left" ? custom.width + 6 : custom.edge === "right" ? -implicitWidth - 6 : (custom.width - implicitWidth) / 2
        y: custom.bar.vertical ? (custom.height - implicitHeight) / 2 : custom.edge === "bottom" ? -implicitHeight - 6 : custom.height + 6
    }
}
