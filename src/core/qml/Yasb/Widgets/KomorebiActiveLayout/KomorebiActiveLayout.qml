pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: activeLayoutWidget

    component LayoutIcons: QtObject {
        property string bsp
        property string columns
        property string rows
        property string grid
        property string scrolling
        property string verticalStack
        property string horizontalStack
        property string ultrawideVerticalStack
        property string rightMainVerticalStack
        property string monocle
        property string maximized
        property string floating
        property string paused
    }

    component Settings: QtObject {
        required property Theme theme

        // Label template: {icon}, {layout_name}
        property string label: "{icon} {layout_name}"
        property string offlineLabel: "Komorebi Offline"
        property bool hideIfOffline: true
        property bool enableScrollSwitching: true
        property bool reverseScrollDirection: false
        property int horizontalPadding: 8
        property int verticalPadding: 4
        property int spacing: 6
        property int iconSize: theme.bar.iconFont.pixelSize
        property int popupWidth: 256
        property string popupAlignment: "center"
        property color textColor: theme.colors.text
        property color hoveredColor: theme.colors.hover
        property color activeColor: theme.colors.selected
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
        readonly property LayoutIcons layoutIcons: LayoutIcons {
            bsp: "\uecb3"
            columns: "\uf57c"
            rows: "\uf57e"
            grid: "\uf0e2"
            scrolling: "\ue76c"
            verticalStack: "\ue8a1"
            horizontalStack: "\ue8a9"
            ultrawideVerticalStack: "\ue90c"
            rightMainVerticalStack: "\ue90d"
            monocle: "\ue740"
            maximized: "\ue922"
            floating: "\ue718"
            paused: "\ue769"
        }
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: activeLayoutWidget.theme
    }

    readonly property QtObject model: workspaceModel
    readonly property bool vertical: bar.vertical
    readonly property string edge: bar.edge
    readonly property bool online: workspaceModel.connected
    readonly property var activeWorkspace: workspaceModel.workspaces.find(ws => ws.active) ?? null
    readonly property string layoutName: resolveLayoutName()
    readonly property string layoutIcon: resolveLayoutIcon(layoutName)
    readonly property string barText: online ? settings.label.replace(/\{icon\}/g, "").replace(/\{layout_name\}/g, layoutName).trim() : settings.offlineLabel
    readonly property bool shown: online || (!settings.hideIfOffline && settings.offlineLabel !== "")
    property real scrolled: 0

    readonly property var layoutOptions: [
        { name: "BSP", label: qsTr("BSP"), icon: settings.layoutIcons.bsp },
        { name: "Columns", label: qsTr("Columns"), icon: settings.layoutIcons.columns },
        { name: "Rows", label: qsTr("Rows"), icon: settings.layoutIcons.rows },
        { name: "Grid", label: qsTr("Grid"), icon: settings.layoutIcons.grid },
        { name: "Scrolling", label: qsTr("Scrolling"), icon: settings.layoutIcons.scrolling },
        { name: "VerticalStack", label: qsTr("Vertical Stack"), icon: settings.layoutIcons.verticalStack },
        { name: "HorizontalStack", label: qsTr("Horizontal Stack"), icon: settings.layoutIcons.horizontalStack },
        { name: "UltrawideVerticalStack", label: qsTr("Ultrawide Stack"), icon: settings.layoutIcons.ultrawideVerticalStack },
        { name: "RightMainVerticalStack", label: qsTr("Right Main Stack"), icon: settings.layoutIcons.rightMainVerticalStack }
    ]

    function resolveLayoutName(): string {
        if (!online)
            return ""
        if (workspaceModel.paused)
            return "Paused"
        if (activeWorkspace && !activeWorkspace.tile)
            return "Floating"
        if (activeWorkspace && activeWorkspace.maximized)
            return "Maximized"
        if (activeWorkspace && activeWorkspace.monocle)
            return "Monocle"
        return workspaceModel.activeLayout || (activeWorkspace ? activeWorkspace.layout : "")
    }

    function resolveLayoutIcon(name: string): string {
        const icons = settings.layoutIcons
        switch (name) {
        case "Paused": return icons.paused
        case "Floating": return icons.floating
        case "Maximized": return icons.maximized
        case "Monocle": return icons.monocle
        case "BSP": return icons.bsp
        case "Columns": return icons.columns
        case "Rows": return icons.rows
        case "Grid": return icons.grid
        case "Scrolling": return icons.scrolling
        case "VerticalStack": return icons.verticalStack
        case "HorizontalStack": return icons.horizontalStack
        case "UltrawideVerticalStack": return icons.ultrawideVerticalStack
        case "RightMainVerticalStack": return icons.rightMainVerticalStack
        default: return icons.bsp
        }
    }

    function placePopup() {
        popup.place(activeLayoutWidget, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (!online)
            return
        if (popup.visible) {
            popup.close()
        } else {
            placePopup()
            popup.open()
        }
    }

    implicitWidth: !shown ? 0 : trigger.implicitWidth
    implicitHeight: !shown ? 0 : trigger.implicitHeight
    visible: shown
    Component.onDestruction: popup.hide()

    KomorebiWorkspacesModel {
        id: workspaceModel
        screenName: activeLayoutWidget.bar.screenName
    }

    Connections {
        target: activeLayoutWidget.Window.window
        function onVisibleChanged() { if (!activeLayoutWidget.Window.window?.visible) popup.hide() }
        function onXChanged() { if (popup.visible) activeLayoutWidget.placePopup() }
        function onYChanged() { if (popup.visible) activeLayoutWidget.placePopup() }
    }

    AbstractButton {
        id: trigger

        objectName: "layoutButton"
        x: Math.max(0, Math.round((parent.width - width) / 2))
        anchors.verticalCenter: parent.verticalCenter
        hoverEnabled: true
        leftPadding: activeLayoutWidget.settings.horizontalPadding
        rightPadding: activeLayoutWidget.settings.horizontalPadding
        topPadding: activeLayoutWidget.settings.verticalPadding
        bottomPadding: activeLayoutWidget.settings.verticalPadding
        Accessible.role: Accessible.Button
        Accessible.name: activeLayoutWidget.online ? activeLayoutWidget.layoutName : activeLayoutWidget.settings.offlineLabel
        onClicked: activeLayoutWidget.togglePopup()

        HoverHandler {
            cursorShape: Qt.PointingHandCursor
        }

        background: Rectangle {
            radius: 4
            visible: trigger.hovered
            color: activeLayoutWidget.settings.hoveredColor
        }

        contentItem: Row {
            spacing: activeLayoutWidget.settings.spacing

            Text {
                objectName: "layoutIcon"
                anchors.verticalCenter: parent.verticalCenter
                visible: activeLayoutWidget.online && text !== ""
                text: activeLayoutWidget.layoutIcon
                textFormat: Text.PlainText
                color: activeLayoutWidget.settings.textColor
                font.family: activeLayoutWidget.settings.iconFont.family
                font.weight: activeLayoutWidget.settings.iconFont.weight
                font.variableAxes: activeLayoutWidget.settings.iconFont.variableAxes
                font.pixelSize: activeLayoutWidget.settings.iconSize
            }

            Label {
                objectName: "layoutLabel"
                anchors.verticalCenter: parent.verticalCenter
                visible: (!activeLayoutWidget.vertical || !activeLayoutWidget.online) && text !== ""
                text: activeLayoutWidget.barText
                textFormat: Text.PlainText
                color: activeLayoutWidget.settings.textColor
                font: activeLayoutWidget.settings.font
            }
        }
    }

    TapHandler {
        acceptedButtons: Qt.RightButton
        enabled: activeLayoutWidget.online
        onTapped: workspaceModel.nextLayout()
    }

    TapHandler {
        acceptedButtons: Qt.MiddleButton
        enabled: activeLayoutWidget.online
        onTapped: workspaceModel.prevLayout()
    }

    WheelHandler {
        enabled: activeLayoutWidget.settings.enableScrollSwitching && activeLayoutWidget.online && !workspaceModel.paused
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: event => {
            activeLayoutWidget.scrolled += event.angleDelta.y || event.angleDelta.x
            if (Math.abs(activeLayoutWidget.scrolled) < 120)
                return
            const delta = activeLayoutWidget.settings.reverseScrollDirection ? -activeLayoutWidget.scrolled : activeLayoutWidget.scrolled
            activeLayoutWidget.scrolled = 0
            workspaceModel.cycleLayout(delta > 0 ? -1 : 1)
        }
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        objectName: "layoutPopup"
        title: qsTr("Komorebi Layout")
        anchor: activeLayoutWidget
        font: activeLayoutWidget.settings.popupFont
        theme: activeLayoutWidget.theme
        backdropItem: panel
        width: Math.min(Math.max(200, activeLayoutWidget.settings.popupWidth), activeLayoutWidget.Screen.width - 32)
        height: Math.min(popupContent.implicitHeight, activeLayoutWidget.Screen.desktopAvailableHeight - 40)
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: activeLayoutWidget.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: activeLayoutWidget.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: { if (!visible) reveal = 0 }
        onHeightChanged: { if (visible) activeLayoutWidget.placePopup() }
        onWidthChanged: { if (visible) activeLayoutWidget.placePopup() }

        Rectangle {
            id: panel

            anchors.fill: parent
            radius: activeLayoutWidget.settings.popupRadius
            color: activeLayoutWidget.settings.popupColor
            border.width: 1
            border.color: activeLayoutWidget.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.9 + popup.reveal * 0.1
            transformOrigin: activeLayoutWidget.edge === "bottom" ? Item.Bottom
                : activeLayoutWidget.edge === "left" ? Item.Left
                : activeLayoutWidget.edge === "right" ? Item.Right : Item.Top
            clip: true

            component PopupText: Text {
                color: activeLayoutWidget.settings.popupTextColor
                font: activeLayoutWidget.settings.popupFont
                textFormat: Text.PlainText
            }

            ColumnLayout {
                id: popupContent

                anchors.fill: parent
                spacing: 0

                PopupText {
                    Layout.fillWidth: true
                    Layout.leftMargin: 14
                    Layout.rightMargin: 14
                    Layout.topMargin: 12
                    Layout.bottomMargin: 8
                    text: qsTr("Layout")
                    font: activeLayoutWidget.settings.popupTitleFont
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: activeLayoutWidget.settings.popupDividerColor
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: 6
                    spacing: 2

                    Repeater {
                        model: activeLayoutWidget.layoutOptions

                        delegate: AbstractButton {
                            id: optionBtn

                            required property var modelData
                            readonly property bool selected: workspaceModel.activeLayout === modelData.name

                            objectName: "layoutOption-" + modelData.name
                            Layout.fillWidth: true
                            leftPadding: 10
                            rightPadding: 10
                            topPadding: 7
                            bottomPadding: 7
                            hoverEnabled: true
                            onClicked: {
                                workspaceModel.changeLayout(optionBtn.modelData.name)
                                popup.close()
                            }

                            background: Rectangle {
                                radius: 4
                                visible: optionBtn.selected || optionBtn.hovered
                                color: optionBtn.selected ? activeLayoutWidget.settings.activeColor : activeLayoutWidget.settings.popupHoverColor
                            }

                            contentItem: RowLayout {
                                spacing: 10

                                PopupText {
                                    text: optionBtn.modelData.icon
                                    font.family: activeLayoutWidget.settings.popupIconFont.family
                                    font.weight: activeLayoutWidget.settings.popupIconFont.weight
                                    font.variableAxes: activeLayoutWidget.settings.popupIconFont.variableAxes
                                    font.pixelSize: activeLayoutWidget.settings.popupIconSize
                                }

                                PopupText {
                                    Layout.fillWidth: true
                                    text: optionBtn.modelData.label
                                }

                                PopupText {
                                    visible: optionBtn.selected
                                    text: "\ue73e"
                                    font.family: activeLayoutWidget.settings.popupIconFont.family
                                    font.weight: activeLayoutWidget.settings.popupIconFont.weight
                                    font.variableAxes: activeLayoutWidget.settings.popupIconFont.variableAxes
                                    font.pixelSize: activeLayoutWidget.settings.popupIconSize
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: activeLayoutWidget.settings.popupDividerColor
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 8
                    spacing: 6

                    Button {
                        objectName: "flipHorizontal"
                        Layout.fillWidth: true
                        leftPadding: 8
                        rightPadding: 8
                        topPadding: 5
                        bottomPadding: 5
                        text: qsTr("Flip H")
                        onClicked: workspaceModel.flipLayout("horizontal")
                    }

                    Button {
                        objectName: "flipVertical"
                        Layout.fillWidth: true
                        leftPadding: 8
                        rightPadding: 8
                        topPadding: 5
                        bottomPadding: 5
                        text: qsTr("Flip V")
                        onClicked: workspaceModel.flipLayout("vertical")
                    }

                    Button {
                        objectName: "flipBoth"
                        Layout.fillWidth: true
                        leftPadding: 8
                        rightPadding: 8
                        topPadding: 5
                        bottomPadding: 5
                        text: qsTr("Both")
                        onClicked: workspaceModel.flipLayout("horizontal-and-vertical")
                    }
                }
            }
        }
    }
}
