pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: grouper

    component Settings: QtObject {
        required property Theme theme

        // Child widget names (e.g. ["Cpu", "Memory"]) or { name, url } objects
        property var widgets: []
        // Show toggle button to collapse/expand children
        property bool collapsible: true
        // Default collapsed state when no persisted state exists yet
        property bool collapsed: false
        // Persist collapsed state across restarts in DataFolder
        property bool rememberState: true
        // Key used inside state.json so multiple Grouper instances can store separate states
        property string stateKey: "default"
        // Child widget names that stay visible while collapsed
        property list<string> excludeWidgets: []
        // Hide the entire grouper when no child widget is visible
        property bool hideEmpty: false
        // Position of the collapse toggle button: "left" or "right"
        property string labelPosition: "left"
        // Hotkey to toggle collapse state
        property string hotkey: ""
        // Segoe Fluent Icons escapes
        property string expandedIcon: "\ue76b"
        property string collapsedIcon: "\ue76c"
        property string expandedLabel: ""
        property string collapsedLabel: ""
        property int iconSize: theme.bar.iconFont.pixelSize
        property int spacing: 6
        property int horizontalPadding: 6
        property int verticalPadding: 4
        property color textColor: theme.colors.text
        property color hoveredColor: theme.colors.hover
        property font font
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: grouper.theme
    }

    readonly property bool vertical: bar.vertical
    readonly property string stateFile: dataFolder.file("state.json")
    property bool isCollapsed: settings.collapsed
    property bool stateLoaded: false
    property int visibleChildCount: 0

    readonly property bool toggleOnLeft: settings.labelPosition.toLowerCase() !== "right"
    readonly property bool showToggle: settings.collapsible && (settings.expandedIcon !== "" || settings.collapsedIcon !== "" || settings.expandedLabel !== "" || settings.collapsedLabel !== "")
    readonly property bool hasVisibleContent: showToggle || !settings.hideEmpty || visibleChildCount > 0

    function entryName(entry: var): string {
        if (typeof entry === "string")
            return entry
        if (entry && typeof entry.name === "string")
            return entry.name
        return ""
    }

    function resolveWidgetUrl(entry: var): string {
        if (entry && typeof entry === "object" && typeof entry.url === "string" && entry.url !== "")
            return entry.url
        const name = entryName(entry)
        if (name === "")
            return ""
        const slots = bar?.context?.widgets ?? {}
        for (const slotName of Object.keys(slots)) {
            const items = slots[slotName]
            if (!Array.isArray(items))
                continue
            for (const item of items) {
                if (item && item.name === name && typeof item.url === "string" && item.url !== "")
                    return item.url
            }
        }
        return Qt.resolvedUrl("../" + name + "/" + name + ".qml").toString()
    }

    function isExcluded(name: string): bool {
        const excluded = settings.excludeWidgets
        if (!excluded || !excluded.length)
            return false
        for (let i = 0; i < excluded.length; i++) {
            if (excluded[i] === name)
                return true
        }
        return false
    }

    function isChildAllowed(name: string): bool {
        if (!settings.collapsible || !isCollapsed)
            return true
        return isExcluded(name)
    }

    function readStateMap(): var {
        if (stateFile === "")
            return {}
        const raw = FileStore.read(stateFile)
        if (!raw)
            return {}
        try {
            const parsed = JSON.parse(raw)
            if (parsed && typeof parsed === "object" && !Array.isArray(parsed))
                return parsed
        } catch (err) {
            console.warn("Grouper: failed to parse state.json:", err)
        }
        return {}
    }

    function loadState() {
        if (!settings.rememberState || stateFile === "") {
            stateLoaded = true
            return
        }
        const saved = readStateMap()
        const key = settings.stateKey || "default"
        if (typeof saved[key] === "boolean")
            isCollapsed = saved[key]
        stateLoaded = true
    }

    function saveState() {
        if (!settings.rememberState || stateFile === "")
            return
        const saved = readStateMap()
        const key = settings.stateKey || "default"
        saved[key] = isCollapsed
        FileStore.write(stateFile, JSON.stringify(saved, null, 2))
    }

    function setCollapsed(collapsed: bool) {
        if (isCollapsed === collapsed)
            return
        isCollapsed = collapsed
        saveState()
        updateVisibleChildren()
    }

    function toggleCollapsed() {
        setCollapsed(!isCollapsed)
    }

    function updateVisibleChildren() {
        let count = 0
        for (let i = 0; i < childRepeater.count; i++) {
            const loader = childRepeater.itemAt(i) as Loader
            if (loader && loader.visible)
                count++
        }
        visibleChildCount = count
    }

    implicitWidth: hasVisibleContent ? layout.implicitWidth : 0
    implicitHeight: hasVisibleContent ? layout.implicitHeight : 0
    visible: hasVisibleContent

    Component.onCompleted: {
        loadState()
        updateVisibleChildren()
    }

    Connections {
        target: grouper.settings
        function onStateKeyChanged() {
            if (grouper.stateLoaded)
                grouper.loadState()
        }
        function onCollapsedChanged() {
            if (!grouper.settings.rememberState && grouper.isCollapsed !== grouper.settings.collapsed) {
                grouper.isCollapsed = grouper.settings.collapsed
                grouper.updateVisibleChildren()
            }
        }
    }

    DataFolder {
        id: dataFolder
    }

    Hotkey {
        keys: grouper.settings.hotkey
        onActivated: grouper.toggleCollapsed()
    }

    component ToggleButton: AbstractButton {
        id: toggle

        objectName: "toggleButton"
        hoverEnabled: true
        leftPadding: grouper.settings.horizontalPadding
        rightPadding: grouper.settings.horizontalPadding
        topPadding: grouper.settings.verticalPadding
        bottomPadding: grouper.settings.verticalPadding
        Accessible.role: Accessible.Button
        Accessible.name: grouper.isCollapsed ? qsTr("Expand group") : qsTr("Collapse group")
        onClicked: grouper.toggleCollapsed()

        HoverHandler {
            cursorShape: Qt.PointingHandCursor
        }

        background: Rectangle {
            radius: 4
            visible: toggle.hovered
            color: grouper.settings.hoveredColor
        }

        contentItem: Row {
            spacing: 4

            Text {
                objectName: "toggleIcon"
                anchors.verticalCenter: parent.verticalCenter
                visible: text !== ""
                text: grouper.isCollapsed ? grouper.settings.collapsedIcon : grouper.settings.expandedIcon
                textFormat: Text.PlainText
                color: grouper.settings.textColor
                font.family: grouper.settings.iconFont.family
                font.weight: grouper.settings.iconFont.weight
                font.variableAxes: grouper.settings.iconFont.variableAxes
                font.pixelSize: grouper.settings.iconSize
            }

            Label {
                objectName: "toggleLabel"
                anchors.verticalCenter: parent.verticalCenter
                visible: !grouper.vertical && text !== ""
                text: grouper.isCollapsed ? grouper.settings.collapsedLabel : grouper.settings.expandedLabel
                textFormat: Text.PlainText
                color: grouper.settings.textColor
                font: grouper.settings.font
            }
        }
    }

    GridLayout {
        id: layout

        x: Math.max(0, Math.round((parent.width - width) / 2))
        anchors.verticalCenter: parent.verticalCenter
        flow: grouper.vertical ? GridLayout.TopToBottom : GridLayout.LeftToRight
        columnSpacing: grouper.settings.spacing
        rowSpacing: grouper.settings.spacing

        ToggleButton {
            Layout.alignment: Qt.AlignCenter
            visible: grouper.showToggle && grouper.toggleOnLeft
        }

        GridLayout {
            id: childrenLayout

            objectName: "childrenLayout"
            Layout.alignment: Qt.AlignCenter
            flow: grouper.vertical ? GridLayout.TopToBottom : GridLayout.LeftToRight
            columnSpacing: grouper.settings.spacing
            rowSpacing: grouper.settings.spacing

            Repeater {
                id: childRepeater

                model: grouper.settings.widgets

                delegate: Loader {
                    id: childLoader

                    required property var modelData
                    readonly property string widgetName: grouper.entryName(modelData)
                    readonly property string widgetUrl: grouper.resolveWidgetUrl(modelData)
                    readonly property bool allowed: grouper.isChildAllowed(widgetName)

                    objectName: "child-" + widgetName
                    Layout.alignment: Qt.AlignCenter
                    active: widgetUrl !== ""
                    visible: status === Loader.Ready && allowed && (item ? item.visible : false)
                    Layout.preferredWidth: visible ? (item ? Math.ceil(item.implicitWidth) : 0) : 0
                    Layout.preferredHeight: visible ? (item ? Math.ceil(item.implicitHeight) : 0) : 0

                    Component.onCompleted: {
                        if (widgetUrl !== "")
                            setSource(widgetUrl, { bar: grouper.bar })
                    }

                    onStatusChanged: {
                        if (status === Loader.Error)
                            console.warn("Grouper: failed to load child widget", widgetName, "from", widgetUrl)
                        grouper.updateVisibleChildren()
                    }

                    onVisibleChanged: grouper.updateVisibleChildren()
                }
            }
        }

        ToggleButton {
            Layout.alignment: Qt.AlignCenter
            visible: grouper.showToggle && !grouper.toggleOnLeft
        }
    }
}
