pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Themes

Item {
    id: komorebiWorkspaces

    component AppIcons: QtObject {
        property bool enabledPopulated
        property bool enabledActive
        property int size
        property int maxIcons
        property bool hideLabel
        property bool hideDuplicates
        property bool hideFloating
    }

    component Settings: QtObject {
        required property Theme theme

        // Text shown instead of the workspaces if komorebi isn't running or is paused
        property string offlineLabel: "Komorebi Offline"
        property string pausedLabel: "Komorebi Paused"
        // Hide the widget in both cases
        property bool hideIfOffline: true
        // Text of the buttons for empty workspaces, workspaces with windows and the active workspace of the monitor.
        // Placeholders: {name}, {index} and {monitor_index}.
        property string emptyLabel: "{index}"
        property string populatedLabel: "{index}"
        property string activeLabel: "{index}"
        // Used as {name} if a workspace has no name in komorebi. Placeholders: {index} and {monitor_index}. Leave it
        // empty to use the index.
        property string defaultName: ""
        // Start {index} and {monitor_index} at 0 instead of 1
        property bool zeroBasedIndex: false
        property bool hideEmptyWorkspaces: false
        // Text shown after the buttons while the float override of komorebi is on. Leave it empty to turn this off.
        property string floatOverrideLabel: "Override Active"
        // Show the layer of the active workspace after the buttons, Tiling or Floating
        property bool showWorkspaceLayer: false
        property string tilingLabel: "Tiling"
        property string floatingLabel: "Floating"
        // Switch workspaces with the mouse wheel: down for the next one, up for the previous one
        property bool enableScrollSwitching: false
        property bool reverseScrollDirection: false
        // Background of the active workspace and of a hovered one
        property color activeColor: theme.colors.selected
        property color hoveredColor: theme.colors.hover
        // Opacity of workspaces without windows
        property real emptyOpacity: 0.5
        // Padding around the label and icons of each button, in pixels
        property int horizontalPadding: 8
        property int verticalPadding: 4
        property int spacing: 4
        property AppIcons appIcons: AppIcons {
            // Show the icons of the windows, for workspaces with windows and for the active workspace
            enabledPopulated: false
            enabledActive: false
            // In pixels
            size: 16
            // Maximum number of icons per workspace, 0 for no limit
            maxIcons: 0
            // Hide the label if the workspace shows icons
            hideLabel: false
            // Show only one icon per app, and none for floating windows
            hideDuplicates: false
            hideFloating: true
        }
        // Text on the bar. By default it uses the color of the theme and the font of the bar. Properties set in font
        // override the bar's font.
        property color textColor: theme.colors.text
        property font font
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: komorebiWorkspaces.theme
    }

    readonly property QtObject model: workspaceModel
    readonly property bool dark: theme.dark
    readonly property bool vertical: bar.vertical
    // komorebi can't switch workspaces while it is paused
    readonly property bool online: workspaceModel.connected && !workspaceModel.paused
    readonly property string offlineText: workspaceModel.paused ? settings.pausedLabel : settings.offlineLabel
    readonly property bool shown: online || (!settings.hideIfOffline && offlineText !== "")
    // The workspace the user has just selected. It is shown as active immediately, because komorebi reports the change
    // a moment later.
    property int switchingTo: -1
    readonly property var activeWorkspace: workspaceModel.workspaces.find(
        workspace => switchingTo >= 0 ? workspace.index === switchingTo : workspace.active) ?? null
    readonly property int activeIndex: activeWorkspace?.index ?? -1
    property real scrolled: 0

    implicitWidth: !shown ? 0 : online ? buttons.implicitWidth : offline.implicitWidth
    implicitHeight: !shown ? 0 : online ? buttons.implicitHeight : offline.implicitHeight
    visible: shown

    function label(workspace: var): string {
        const offset = settings.zeroBasedIndex ? 0 : 1
        const values = { name: "", index: workspace.index + offset, monitor_index: workspaceModel.monitorIndex + offset }
        const fill = template => template.replace(/\{(name|index|monitor_index)\}/g, (_, key) => values[key])
        values.name = workspace.name || fill(settings.defaultName) || String(values.index)
        return fill(workspace.index === activeIndex ? settings.activeLabel : workspace.populated ? settings.populatedLabel : settings.emptyLabel)
    }

    function switchTo(index: int) {
        if (index === activeIndex)
            return
        switchingTo = index
        switchTimeout.restart()
        workspaceModel.activateWorkspace(index)
    }

    Connections {
        target: workspaceModel

        function onDataChanged() {
            if (!komorebiWorkspaces.online || workspaceModel.workspaces[komorebiWorkspaces.switchingTo]?.active)
                komorebiWorkspaces.switchingTo = -1
        }
    }

    Timer {
        id: switchTimeout

        // komorebi didn't switch, so show its active workspace again
        interval: 1500
        onTriggered: komorebiWorkspaces.switchingTo = -1
    }

    KomorebiWorkspacesModel {
        id: workspaceModel

        screenName: komorebiWorkspaces.bar.screenName
        appIcons: ({
            enabledPopulated: komorebiWorkspaces.settings.appIcons.enabledPopulated,
            enabledActive: komorebiWorkspaces.settings.appIcons.enabledActive,
            maxIcons: komorebiWorkspaces.settings.appIcons.maxIcons,
            hideDuplicates: komorebiWorkspaces.settings.appIcons.hideDuplicates,
            hideFloating: komorebiWorkspaces.settings.appIcons.hideFloating
        })
    }

    Label {
        id: offline

        objectName: "offline"
        x: Math.max(0, Math.round((parent.width - width) / 2))
        anchors.verticalCenter: parent.verticalCenter
        visible: !komorebiWorkspaces.online && komorebiWorkspaces.shown
        text: komorebiWorkspaces.offlineText
        textFormat: Text.PlainText
        color: komorebiWorkspaces.settings.textColor
        font: komorebiWorkspaces.settings.font
    }

    GridLayout {
        id: buttons

        x: Math.max(0, Math.round((parent.width - width) / 2))
        anchors.verticalCenter: parent.verticalCenter
        flow: komorebiWorkspaces.vertical ? GridLayout.TopToBottom : GridLayout.LeftToRight
        columnSpacing: komorebiWorkspaces.settings.spacing
        rowSpacing: komorebiWorkspaces.settings.spacing
        visible: komorebiWorkspaces.online

        Repeater {
            model: workspaceModel.workspaces

            delegate: AbstractButton {
                id: button

                required property var modelData
                readonly property bool active: modelData.index === komorebiWorkspaces.activeIndex

                objectName: "workspace-" + modelData.index
                Layout.alignment: Qt.AlignCenter
                visible: !komorebiWorkspaces.settings.hideEmptyWorkspaces || active || modelData.populated
                horizontalPadding: komorebiWorkspaces.settings.horizontalPadding
                verticalPadding: komorebiWorkspaces.settings.verticalPadding
                hoverEnabled: true
                Accessible.name: komorebiWorkspaces.label(modelData)
                onClicked: komorebiWorkspaces.switchTo(modelData.index)

                HoverHandler {
                    cursorShape: Qt.PointingHandCursor
                }

                background: Rectangle {
                    radius: 4
                    color: button.active ? komorebiWorkspaces.settings.activeColor : button.hovered ? komorebiWorkspaces.settings.hoveredColor : "transparent"
                }

                contentItem: GridLayout {
                    flow: komorebiWorkspaces.vertical ? GridLayout.TopToBottom : GridLayout.LeftToRight
                    columnSpacing: 4
                    rowSpacing: 4

                    Label {
                        objectName: "label"
                        Layout.alignment: Qt.AlignCenter
                        visible: text !== "" && (!komorebiWorkspaces.settings.appIcons.hideLabel || button.modelData.icons.length === 0)
                        text: komorebiWorkspaces.label(button.modelData)
                        textFormat: Text.PlainText
                        color: komorebiWorkspaces.settings.textColor
                        font: komorebiWorkspaces.settings.font
                        opacity: button.active || button.modelData.populated ? 1 : komorebiWorkspaces.settings.emptyOpacity
                    }

                    Repeater {
                        model: button.modelData.icons

                        delegate: Image {
                            required property var modelData

                            objectName: "app-icon"
                            Layout.alignment: Qt.AlignCenter
                            Layout.preferredWidth: Math.max(1, komorebiWorkspaces.settings.appIcons.size)
                            Layout.preferredHeight: Layout.preferredWidth
                            sourceSize: Qt.size(Layout.preferredWidth, Layout.preferredHeight)
                            source: modelData.source
                        }
                    }
                }
            }
        }

        // Uses the same padding as the buttons, so that the text is aligned with their labels
        Label {
            objectName: "float-override"
            leftPadding: komorebiWorkspaces.settings.horizontalPadding
            rightPadding: komorebiWorkspaces.settings.horizontalPadding
            topPadding: komorebiWorkspaces.settings.verticalPadding
            bottomPadding: komorebiWorkspaces.settings.verticalPadding
            visible: !komorebiWorkspaces.vertical && workspaceModel.floatOverride && komorebiWorkspaces.activeWorkspace !== null && text !== ""
            text: komorebiWorkspaces.settings.floatOverrideLabel
            textFormat: Text.PlainText
            color: komorebiWorkspaces.settings.textColor
            font: komorebiWorkspaces.settings.font
        }

        Label {
            objectName: "layer"
            leftPadding: komorebiWorkspaces.settings.horizontalPadding
            rightPadding: komorebiWorkspaces.settings.horizontalPadding
            topPadding: komorebiWorkspaces.settings.verticalPadding
            bottomPadding: komorebiWorkspaces.settings.verticalPadding
            visible: !komorebiWorkspaces.vertical && komorebiWorkspaces.settings.showWorkspaceLayer && text !== ""
            text: komorebiWorkspaces.activeWorkspace?.layer === "Tiling" ? komorebiWorkspaces.settings.tilingLabel
                : komorebiWorkspaces.activeWorkspace?.layer === "Floating" ? komorebiWorkspaces.settings.floatingLabel : ""
            textFormat: Text.PlainText
            color: komorebiWorkspaces.settings.textColor
            font: komorebiWorkspaces.settings.font
        }
    }

    WheelHandler {
        enabled: komorebiWorkspaces.settings.enableScrollSwitching && komorebiWorkspaces.online
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: event => {
            // Touchpads send small steps, so add them up until they match a notch of a mouse wheel
            komorebiWorkspaces.scrolled += event.angleDelta.y || event.angleDelta.x
            if (Math.abs(komorebiWorkspaces.scrolled) < 120)
                return
            const delta = komorebiWorkspaces.settings.reverseScrollDirection ? -komorebiWorkspaces.scrolled : komorebiWorkspaces.scrolled
            komorebiWorkspaces.scrolled = 0
            // Start from the workspace shown as active, so that every notch switches one further even if komorebi
            // hasn't reported the last change yet. Scrolling up selects the previous workspace and scrolling down the
            // next one. It wraps around at both ends.
            const count = workspaceModel.workspaces.length
            if (komorebiWorkspaces.activeIndex >= 0)
                komorebiWorkspaces.switchTo((komorebiWorkspaces.activeIndex + (delta > 0 ? count - 1 : 1)) % count)
        }
    }
}
