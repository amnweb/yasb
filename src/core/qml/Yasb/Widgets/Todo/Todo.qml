pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: todoWidget

    component Settings: QtObject {
        required property Theme theme

        // Label placeholders: {count}, {completed}, {pending}
        property string label: "{count}/{completed}"
        property string alternateLabel: "Tasks: {pending}"
        property string icon: "\uf4a0"
        property int iconSize: theme.bar.iconFont.pixelSize
        property string dataPath: ""
        property bool tooltip: true
        property string hotkey: ""
        property string alternateHotkey: ""
        property int popupWidth: 364
        property string popupAlignment: "center"
        property int maxListHeight: 380
        property color textColor: theme.colors.text
        property color accentColor: theme.colors.accent
        property color successColor: theme.colors.success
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
        property color popupSecondaryBackgroundColor: theme.colors.backgroundSecondary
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
        popupTitleFont.pixelSize: 16
        popupTitleFont.weight: 600
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
        property int popupIconSize: 14
        property string checkedIcon: "\ue73e"
        property string uncheckedIcon: "\ue739"
        property string deleteIcon: "\ue74d"
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: todoWidget.theme
    }

    property bool showAlternate: false
    readonly property string edge: bar.edge
    readonly property string description: service.count === 0
        ? qsTr("No tasks")
        : qsTr("%1 pending · %2 completed").arg(service.pendingCount).arg(service.completedCount)

    function labelText(template: string): string {
        return template
            .replace(/\{count\}/g, String(service.count))
            .replace(/\{completed\}/g, String(service.completedCount))
            .replace(/\{pending\}/g, String(service.pendingCount))
    }

    function placePopup() {
        popup.place(todoWidget, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
        } else {
            placePopup()
            popup.open()
            taskInput.forceActiveFocus()
        }
    }

    function submitTask() {
        const title = taskInput.text.trim()
        if (title === "")
            return
        service.add(title)
        taskInput.text = ""
    }

    implicitWidth: barRow.implicitWidth
    implicitHeight: barRow.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: description
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()
    Component.onDestruction: {
        popup.hide()
        service.flush()
    }

    readonly property QtObject service: todoWidget.bar.context.createService("TodoList", todoWidget)
    Binding { target: todoWidget.service; property: "objectName"; value: "service" }
    Binding { target: todoWidget.service; property: "dataPath"; value: todoWidget.settings.dataPath }

    Hotkey { keys: todoWidget.settings.hotkey; onActivated: todoWidget.togglePopup() }
    Hotkey { keys: todoWidget.settings.alternateHotkey; onActivated: todoWidget.showAlternate = !todoWidget.showAlternate }

    Connections {
        target: todoWidget.Window.window
        function onVisibleChanged() { if (!todoWidget.Window.window?.visible) popup.hide() }
        function onXChanged() { if (popup.visible) todoWidget.placePopup() }
        function onYChanged() { if (popup.visible) todoWidget.placePopup() }
    }

    Row {
        id: barRow
        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            visible: todoWidget.settings.icon !== ""
            text: todoWidget.settings.icon
            textFormat: Text.PlainText
            color: todoWidget.settings.textColor
            font.family: todoWidget.settings.iconFont.family
            font.weight: todoWidget.settings.iconFont.weight
            font.variableAxes: todoWidget.settings.iconFont.variableAxes
            font.pixelSize: todoWidget.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            text: todoWidget.labelText(todoWidget.showAlternate ? todoWidget.settings.alternateLabel : todoWidget.settings.label)
            visible: text !== "" && (!todoWidget.bar.vertical || todoWidget.settings.icon === "")
            textFormat: Text.PlainText
            color: todoWidget.settings.textColor
            font: todoWidget.settings.font
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        onClicked: mouse => {
            if (mouse.button === Qt.LeftButton)
                todoWidget.togglePopup()
            else
                todoWidget.showAlternate = !todoWidget.showAlternate
        }
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: todoWidget.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: todoWidget.description
        x: todoWidget.edge === "left" ? todoWidget.width + 6 : todoWidget.edge === "right" ? -implicitWidth - 6 : (todoWidget.width - implicitWidth) / 2
        y: todoWidget.bar.vertical ? (todoWidget.height - implicitHeight) / 2 : todoWidget.edge === "bottom" ? -implicitHeight - 6 : todoWidget.height + 6
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        objectName: "popup"
        title: qsTr("Todo")
        anchor: todoWidget
        font: todoWidget.settings.popupFont
        theme: todoWidget.theme
        backdropItem: panel
        width: Math.min(Math.max(260, todoWidget.settings.popupWidth), todoWidget.Screen.width - 32)
        height: Math.min(popupContent.implicitHeight, todoWidget.Screen.desktopAvailableHeight - 40)
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: todoWidget.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: todoWidget.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: { if (!visible) reveal = 0 }
        onHeightChanged: { if (visible) todoWidget.placePopup() }
        onWidthChanged: { if (visible) todoWidget.placePopup() }

        Rectangle {
            id: panel
            anchors.fill: parent
            radius: todoWidget.settings.popupRadius
            color: todoWidget.settings.popupColor
            border.width: 1
            border.color: todoWidget.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: todoWidget.edge === "bottom" ? Item.Bottom : todoWidget.edge === "left" ? Item.Left
                : todoWidget.edge === "right" ? Item.Right : Item.Top
            clip: true

            component PopupText: Text {
                color: todoWidget.settings.popupTextColor
                font: todoWidget.settings.popupFont
                textFormat: Text.PlainText
            }

            component FilterTab: Button {
                id: filterTab
                required property string mode
                readonly property bool selected: service.filterMode === mode
                hoverEnabled: true
                leftPadding: 10
                rightPadding: 10
                topPadding: 4
                bottomPadding: 4
                onClicked: service.filter(mode)
                contentItem: PopupText {
                    text: filterTab.text
                    color: filterTab.selected ? todoWidget.settings.accentColor : todoWidget.settings.popupSecondaryTextColor
                    font: todoWidget.settings.popupSmallFont
                }
                background: Rectangle {
                    radius: 4
                    color: filterTab.selected || filterTab.hovered ? todoWidget.settings.popupHoverColor : "transparent"
                }
            }

            ColumnLayout {
                id: popupContent
                anchors.fill: parent
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.topMargin: 12
                    Layout.bottomMargin: 8
                    spacing: 8

                    PopupText {
                        Layout.fillWidth: true
                        text: qsTr("Todo")
                        font: todoWidget.settings.popupTitleFont
                    }

                    PopupText {
                        text: qsTr("%1/%2").arg(service.completedCount).arg(service.count)
                        font: todoWidget.settings.popupSmallFont
                        color: todoWidget.settings.popupTertiaryTextColor
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 12
                    Layout.rightMargin: 12
                    Layout.bottomMargin: 8
                    spacing: 4

                    FilterTab { text: qsTr("All"); mode: "all" }
                    FilterTab { text: qsTr("Pending"); mode: "pending" }
                    FilterTab { text: qsTr("Completed"); mode: "completed" }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.bottomMargin: 10
                    spacing: 8

                    TextField {
                        id: taskInput
                        objectName: "taskInput"
                        ContextMenu.menu: null
                        Layout.fillWidth: true
                        placeholderText: qsTr("New task...")
                        onAccepted: todoWidget.submitTask()
                    }

                    Button {
                        text: qsTr("Add")
                        highlighted: true
                        enabled: taskInput.text.trim() !== ""
                        onClicked: todoWidget.submitTask()
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: todoWidget.settings.popupDividerColor
                }

                PopupText {
                    Layout.fillWidth: true
                    Layout.margins: 16
                    visible: taskList.count === 0
                    text: qsTr("No tasks in this view")
                    color: todoWidget.settings.popupSecondaryTextColor
                    font: todoWidget.settings.popupSmallFont
                }

                ListView {
                    id: taskList
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(contentHeight, todoWidget.settings.maxListHeight)
                    visible: count > 0
                    clip: true
                    reuseItems: true
                    topMargin: 4
                    bottomMargin: 4
                    model: service.tasks
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}

                    delegate: ItemDelegate {
                        id: taskRow
                        required property var modelData
                        required property int index

                        width: taskList.width
                        padding: 10
                        leftPadding: 14
                        rightPadding: 14
                        hoverEnabled: true
                        onClicked: if (taskRow.modelData) service.toggle(taskRow.modelData.id)

                        background: Rectangle {
                            color: taskRow.hovered ? todoWidget.settings.popupHoverColor : "transparent"
                        }

                        contentItem: RowLayout {
                            spacing: 10

                            PopupText {
                                text: (taskRow.modelData?.completed ?? false) ? todoWidget.settings.checkedIcon : todoWidget.settings.uncheckedIcon
                                color: (taskRow.modelData?.completed ?? false) ? todoWidget.settings.successColor : todoWidget.settings.popupTertiaryTextColor
                                font.family: todoWidget.settings.popupIconFont.family
                                font.weight: todoWidget.settings.popupIconFont.weight
                                font.variableAxes: todoWidget.settings.popupIconFont.variableAxes
                                font.pixelSize: todoWidget.settings.popupIconSize
                            }

                            PopupText {
                                Layout.fillWidth: true
                                text: taskRow.modelData?.title ?? ""
                                elide: Text.ElideRight
                                font.strikeout: taskRow.modelData?.completed ?? false
                                color: (taskRow.modelData?.completed ?? false) ? todoWidget.settings.popupTertiaryTextColor : todoWidget.settings.popupTextColor
                            }

                            AbstractButton {
                                id: deleteButton
                                implicitWidth: 26
                                implicitHeight: 26
                                hoverEnabled: true
                                Accessible.name: qsTr("Delete task")
                                onClicked: if (taskRow.modelData) service.delete(taskRow.modelData.id)
                                contentItem: PopupText {
                                    text: todoWidget.settings.deleteIcon
                                    color: todoWidget.settings.popupTertiaryTextColor
                                    font.family: todoWidget.settings.popupIconFont.family
                                    font.weight: todoWidget.settings.popupIconFont.weight
                                    font.variableAxes: todoWidget.settings.popupIconFont.variableAxes
                                    font.pixelSize: todoWidget.settings.popupIconSize
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                background: Rectangle {
                                    radius: 4
                                    color: deleteButton.hovered ? todoWidget.settings.popupHoverColor : "transparent"
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 1
                    Layout.rightMargin: 1
                    Layout.bottomMargin: 1
                    implicitHeight: 38
                    bottomLeftRadius: todoWidget.settings.popupRadius - 1
                    bottomRightRadius: todoWidget.settings.popupRadius - 1
                    color: todoWidget.settings.popupSecondaryBackgroundColor

                    Rectangle {
                        width: parent.width
                        height: 1
                        color: todoWidget.settings.popupDividerColor
                    }

                    Button {
                        anchors.right: parent.right
                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Clear completed")
                        enabled: service.completedCount > 0
                        flat: true
                        onClicked: service.clearCompleted()
                    }
                }
            }
        }
    }
}
