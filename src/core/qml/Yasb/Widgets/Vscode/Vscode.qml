pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: vscodeWidget

    component PopupIcons: QtObject {
        property string folder
        property string file
        property string remote
        property string refresh
        property string search
    }

    component Settings: QtObject {
        required property Theme theme

        property string icon: "\ue70b"
        property string label: ""
        property int iconSize: theme.bar.iconFont.pixelSize
        property string stateStoragePath: ""
        property string cliCommand: "code"
        property int maxItems: 30
        property bool tooltip: true
        property string hotkey: ""
        property int popupWidth: 360
        property int maxListHeight: 400
        property string popupAlignment: "center"
        property color textColor: theme.colors.text
        property font font
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes

        property color popupColor: theme.popup.background
        property color popupBorderColor: theme.popup.border
        property color popupTextColor: theme.colors.text
        property color popupSecondaryTextColor: theme.colors.textSecondary
        property color popupTertiaryTextColor: theme.colors.textTertiary
        property color popupCardColor: theme.colors.card
        property color popupCardBorderColor: theme.colors.cardBorder
        property color popupDividerColor: theme.colors.divider
        property color popupHoverColor: theme.colors.hover
        property color popupSelectedColor: theme.colors.selected
        property color popupControlColor: theme.colors.control
        property color popupControlBorderColor: theme.colors.controlBorder
        property color accentColor: theme.colors.accent
        property real popupRadius: theme.popup.radius
        property real popupGap: theme.popup.gap
        property int popupOpenDuration: theme.popup.openDuration
        property int popupCloseDuration: theme.popup.closeDuration
        property font popupFont
        popupFont.family: theme.popup.font.family
        popupFont.pixelSize: 13
        property font popupSmallFont
        popupSmallFont.family: theme.popup.font.family
        popupSmallFont.pixelSize: 11
        property font popupTitleFont
        popupTitleFont.family: theme.popup.font.family
        popupTitleFont.pixelSize: 15
        popupTitleFont.weight: 600
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
        property int popupIconSize: 15
        readonly property PopupIcons popupIcons: PopupIcons {
            folder: "\ue8b7"
            file: "\ue8a5"
            remote: "\ue968"
            refresh: "\ue72c"
            search: "\ue721"
        }
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: vscodeWidget.theme
    }

    readonly property bool dark: theme.dark
    readonly property string edge: bar.edge

    function placePopup() {
        popup.place(vscodeWidget, edge, settings.popupGap, settings.popupAlignment)
    }

    function openPopup() {
        recents.refresh()
        if (popup.visible)
            return
        placePopup()
        popup.open()
    }

    function togglePopup() {
        if (popup.visible)
            popup.close()
        else
            openPopup()
    }

    implicitWidth: row.implicitWidth
    implicitHeight: row.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: settings.label || qsTr("VS Code Recents")
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()

    Component.onDestruction: popup.hide()

    readonly property QtObject recents: vscodeWidget.bar.context.createService("VSCodeRecents", vscodeWidget)
    Binding { target: vscodeWidget.recents; property: "stateStoragePath"; value: vscodeWidget.settings.stateStoragePath }
    Binding { target: vscodeWidget.recents; property: "cliCommand"; value: vscodeWidget.settings.cliCommand }

    Hotkey {
        keys: vscodeWidget.settings.hotkey
        onActivated: vscodeWidget.togglePopup()
    }

    Connections {
        target: vscodeWidget.Window.window

        function onVisibleChanged() {
            if (!vscodeWidget.Window.window?.visible)
                popup.hide()
        }

        function onXChanged() {
            if (popup.visible)
                vscodeWidget.placePopup()
        }

        function onYChanged() {
            if (popup.visible)
                vscodeWidget.placePopup()
        }
    }

    Connections {
        target: popup

        function onHeightChanged() {
            if (popup.visible)
                vscodeWidget.placePopup()
        }
    }

    Row {
        id: row

        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== ""
            text: vscodeWidget.settings.icon
            color: vscodeWidget.settings.textColor
            font.family: vscodeWidget.settings.iconFont.family
            font.weight: vscodeWidget.settings.iconFont.weight
            font.variableAxes: vscodeWidget.settings.iconFont.variableAxes
            font.pixelSize: vscodeWidget.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && !vscodeWidget.bar.vertical
            text: vscodeWidget.settings.label
            textFormat: Text.PlainText
            color: vscodeWidget.settings.textColor
            font: vscodeWidget.settings.font
        }
    }

    MouseArea {
        id: area

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: vscodeWidget.togglePopup()
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: vscodeWidget.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: qsTr("VS Code Recents")
        x: vscodeWidget.edge === "left" ? vscodeWidget.width + 6 : vscodeWidget.edge === "right" ? -implicitWidth - 6 : (vscodeWidget.width - implicitWidth) / 2
        y: vscodeWidget.bar.vertical ? (vscodeWidget.height - implicitHeight) / 2 : vscodeWidget.edge === "bottom" ? -implicitHeight - 6 : vscodeWidget.height + 6
    }

    component FilterButton: Rectangle {
        id: filterBtn

        property string labelText: ""
        property string filterKey: "all"
        property bool active: false
        signal triggered

        function trigger() {
            triggered()
        }

        Layout.fillWidth: true
        implicitHeight: 26
        radius: 5
        color: active ? vscodeWidget.settings.popupSelectedColor : filterArea.containsMouse ? vscodeWidget.settings.popupHoverColor : "transparent"
        border.width: active ? 1 : 0
        border.color: vscodeWidget.settings.popupCardBorderColor
        Accessible.role: Accessible.Button
        Accessible.name: labelText
        Accessible.onPressAction: filterBtn.triggered()

        Text {
            anchors.centerIn: parent
            text: filterBtn.labelText
            textFormat: Text.PlainText
            color: filterBtn.active ? vscodeWidget.settings.popupTextColor : vscodeWidget.settings.popupSecondaryTextColor
            font: vscodeWidget.settings.popupSmallFont
        }

        MouseArea {
            id: filterArea

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: filterBtn.triggered()
        }
    }

    BackdropPopup {
        id: popup

        property real reveal: 0
        property string activeFilter: "all"
        readonly property var filteredProjects: {
            if (!popup.visible)
                return []
            const projects = recents.projects || []
            const q = searchInput.text.trim().toLowerCase()
            const out = []
            const limit = vscodeWidget.settings.maxItems
            for (const item of projects) {
                if (activeFilter === "folders" && item.type !== "folder")
                    continue
                if (activeFilter === "files" && item.type !== "file")
                    continue
                if (activeFilter === "remote" && !item.isRemote)
                    continue
                if (q && !(item.name ?? "").toLowerCase().includes(q) && !(item.path ?? "").toLowerCase().includes(q))
                    continue
                out.push(item)
                if (limit > 0 && out.length >= limit)
                    break
            }
            return out
        }

        objectName: "popup"
        title: qsTr("VS Code Recents")
        width: vscodeWidget.settings.popupWidth
        height: vscodeWidget.Screen.desktopAvailableHeight > 40
            ? Math.min(popupContent.implicitHeight, vscodeWidget.Screen.desktopAvailableHeight - 40)
            : popupContent.implicitHeight
        anchor: vscodeWidget
        font: vscodeWidget.settings.popupFont
        theme: vscodeWidget.theme
        backdropItem: surface
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: vscodeWidget.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: vscodeWidget.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }

        Rectangle {
            id: surface

            anchors.fill: parent
            radius: vscodeWidget.settings.popupRadius
            color: vscodeWidget.settings.popupColor
            border.width: 1
            border.color: vscodeWidget.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.92 + popup.reveal * 0.08
            clip: true

            ColumnLayout {
                id: popupContent

                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 0

                // Header
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 14
                    Layout.rightMargin: 10
                    Layout.topMargin: 12
                    Layout.bottomMargin: 8
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Recent Workspaces")
                        textFormat: Text.PlainText
                        color: vscodeWidget.settings.popupTextColor
                        font: vscodeWidget.settings.popupTitleFont
                    }

                    Rectangle {
                        objectName: "refreshButton"
                        Layout.preferredWidth: 26
                        Layout.preferredHeight: 26
                        radius: 4
                        color: refreshArea.containsMouse ? vscodeWidget.settings.popupHoverColor : "transparent"

                        Text {
                            anchors.centerIn: parent
                            text: vscodeWidget.settings.popupIcons.refresh
                            color: vscodeWidget.settings.popupSecondaryTextColor
                            font.family: vscodeWidget.settings.popupIconFont.family
                            font.weight: vscodeWidget.settings.popupIconFont.weight
                            font.variableAxes: vscodeWidget.settings.popupIconFont.variableAxes
                            font.pixelSize: vscodeWidget.settings.popupIconSize
                        }

                        MouseArea {
                            id: refreshArea

                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: recents.refresh()
                        }
                    }
                }

                // Search input
                TextField {
                    id: searchInput

                    objectName: "searchInput"
                    Layout.fillWidth: true
                    Layout.leftMargin: 12
                    Layout.rightMargin: 12
                    Layout.bottomMargin: 8
                    placeholderText: qsTr("Search recent projects...")
                    color: vscodeWidget.settings.popupTextColor
                    font: vscodeWidget.settings.popupFont
                    background: Rectangle {
                        radius: 6
                        color: vscodeWidget.settings.popupControlColor
                        border.width: 1
                        border.color: searchInput.activeFocus ? vscodeWidget.settings.accentColor : vscodeWidget.settings.popupControlBorderColor
                    }
                }

                // Filter bar
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 12
                    Layout.rightMargin: 12
                    Layout.bottomMargin: 8
                    spacing: 4

                    FilterButton {
                        objectName: "filterAll"
                        labelText: qsTr("All")
                        filterKey: "all"
                        active: popup.activeFilter === "all"
                        onTriggered: popup.activeFilter = "all"
                    }

                    FilterButton {
                        objectName: "filterFolders"
                        labelText: qsTr("Folders")
                        filterKey: "folders"
                        active: popup.activeFilter === "folders"
                        onTriggered: popup.activeFilter = "folders"
                    }

                    FilterButton {
                        objectName: "filterFiles"
                        labelText: qsTr("Files")
                        filterKey: "files"
                        active: popup.activeFilter === "files"
                        onTriggered: popup.activeFilter = "files"
                    }

                    FilterButton {
                        objectName: "filterRemote"
                        labelText: qsTr("Remote")
                        filterKey: "remote"
                        active: popup.activeFilter === "remote"
                        onTriggered: popup.activeFilter = "remote"
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: vscodeWidget.settings.popupDividerColor
                }

                // Empty state
                Text {
                    objectName: "emptyState"
                    Layout.fillWidth: true
                    Layout.margins: 24
                    visible: popup.filteredProjects.length === 0
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("No recent workspaces found")
                    textFormat: Text.PlainText
                    color: vscodeWidget.settings.popupTertiaryTextColor
                    font: vscodeWidget.settings.popupFont
                }

                // List of recent items
                Flickable {
                    id: list

                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(contentHeight, vscodeWidget.settings.maxListHeight)
                    visible: popup.filteredProjects.length > 0
                    clip: true
                    contentHeight: listColumn.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}

                    ColumnLayout {
                        id: listColumn

                        width: list.width
                        spacing: 2

                        Repeater {
                            model: popup.filteredProjects

                            delegate: Rectangle {
                                id: projectRow

                                required property var modelData
                                required property int index

                                function trigger() {
                                    recents.open(modelData.uri)
                                    popup.close()
                                }

                                objectName: "project-" + index
                                Layout.fillWidth: true
                                Layout.leftMargin: 6
                                Layout.rightMargin: 6
                                implicitHeight: 46
                                radius: 6
                                color: itemArea.containsMouse ? vscodeWidget.settings.popupHoverColor : "transparent"
                                Accessible.role: Accessible.Button
                                Accessible.name: modelData.name || ""
                                Accessible.onPressAction: projectRow.trigger()

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    spacing: 10

                                    Text {
                                        text: projectRow.modelData.isRemote ? vscodeWidget.settings.popupIcons.remote
                                            : projectRow.modelData.type === "file" ? vscodeWidget.settings.popupIcons.file
                                            : vscodeWidget.settings.popupIcons.folder
                                        color: vscodeWidget.settings.popupSecondaryTextColor
                                        font.family: vscodeWidget.settings.popupIconFont.family
                                        font.weight: vscodeWidget.settings.popupIconFont.weight
                                        font.variableAxes: vscodeWidget.settings.popupIconFont.variableAxes
                                        font.pixelSize: vscodeWidget.settings.popupIconSize
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        spacing: 1

                                        Text {
                                            Layout.fillWidth: true
                                            text: projectRow.modelData.name || ""
                                            textFormat: Text.PlainText
                                            elide: Text.ElideRight
                                            color: vscodeWidget.settings.popupTextColor
                                            font: vscodeWidget.settings.popupFont
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: projectRow.modelData.subtitle || ""
                                            textFormat: Text.PlainText
                                            elide: Text.ElideMiddle
                                            color: vscodeWidget.settings.popupTertiaryTextColor
                                            font: vscodeWidget.settings.popupSmallFont
                                        }
                                    }
                                }

                                MouseArea {
                                    id: itemArea

                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: projectRow.trigger()
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
