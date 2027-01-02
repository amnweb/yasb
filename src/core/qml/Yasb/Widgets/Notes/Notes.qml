pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: notesWidget

    component Settings: QtObject {
        required property Theme theme

        // Label placeholders: {count}
        property string label: "{count}"
        property string alternateLabel: "{count} notes"
        property string icon: "\ue70b"
        property int iconSize: theme.bar.iconFont.pixelSize
        property string dataPath: ""
        property bool showDateTime: true
        property bool tooltip: true
        property string hotkey: ""
        property string alternateHotkey: ""
        property int popupWidth: 364
        property string popupAlignment: "center"
        property int maxListHeight: 380
        property color textColor: theme.colors.text
        property color accentColor: theme.colors.accent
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
        property string copyIcon: "\ue8c8"
        property string editIcon: "\ue70f"
        property string deleteIcon: "\ue74d"
        property string pinIcon: "\ue718"
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: notesWidget.theme
    }

    property bool showAlternate: false
    readonly property string edge: bar.edge
    readonly property string description: service.count === 0
        ? qsTr("No notes")
        : qsTr("%n note(s)", "", service.count)

    function labelText(template: string): string {
        return template.replace(/\{count\}/g, String(service.count))
    }

    function placePopup() {
        popup.place(notesWidget, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
        } else {
            placePopup()
            popup.open()
            noteInput.forceActiveFocus()
        }
    }

    function submitNote() {
        const text = noteInput.text.trim()
        if (text === "")
            return
        if (popup.editingId >= 0) {
            service.update(popup.editingId, text)
            popup.editingId = -1
        } else {
            service.add(text)
        }
        noteInput.text = ""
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

    readonly property QtObject service: notesWidget.bar.context.createService("NotesStore", notesWidget)
    Binding { target: notesWidget.service; property: "objectName"; value: "service" }
    Binding { target: notesWidget.service; property: "dataPath"; value: notesWidget.settings.dataPath }

    Hotkey { keys: notesWidget.settings.hotkey; onActivated: notesWidget.togglePopup() }
    Hotkey { keys: notesWidget.settings.alternateHotkey; onActivated: notesWidget.showAlternate = !notesWidget.showAlternate }

    Connections {
        target: notesWidget.Window.window
        function onVisibleChanged() { if (!notesWidget.Window.window?.visible) popup.hide() }
        function onXChanged() { if (popup.visible) notesWidget.placePopup() }
        function onYChanged() { if (popup.visible) notesWidget.placePopup() }
    }

    Row {
        id: barRow
        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            visible: notesWidget.settings.icon !== ""
            text: notesWidget.settings.icon
            textFormat: Text.PlainText
            color: notesWidget.settings.textColor
            font.family: notesWidget.settings.iconFont.family
            font.weight: notesWidget.settings.iconFont.weight
            font.variableAxes: notesWidget.settings.iconFont.variableAxes
            font.pixelSize: notesWidget.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            text: notesWidget.labelText(notesWidget.showAlternate ? notesWidget.settings.alternateLabel : notesWidget.settings.label)
            visible: text !== "" && (!notesWidget.bar.vertical || notesWidget.settings.icon === "")
            textFormat: Text.PlainText
            color: notesWidget.settings.textColor
            font: notesWidget.settings.font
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
                notesWidget.togglePopup()
            else
                notesWidget.showAlternate = !notesWidget.showAlternate
        }
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: notesWidget.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: notesWidget.description
        x: notesWidget.edge === "left" ? notesWidget.width + 6 : notesWidget.edge === "right" ? -implicitWidth - 6 : (notesWidget.width - implicitWidth) / 2
        y: notesWidget.bar.vertical ? (notesWidget.height - implicitHeight) / 2 : notesWidget.edge === "bottom" ? -implicitHeight - 6 : notesWidget.height + 6
    }

    BackdropPopup {
        id: popup

        property real reveal: 0
        property int editingId: -1

        objectName: "popup"
        title: qsTr("Notes")
        anchor: notesWidget
        font: notesWidget.settings.popupFont
        theme: notesWidget.theme
        backdropItem: panel
        width: Math.min(Math.max(260, notesWidget.settings.popupWidth), notesWidget.Screen.width - 32)
        height: Math.min(popupContent.implicitHeight, notesWidget.Screen.desktopAvailableHeight - 40)
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: notesWidget.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: notesWidget.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible) {
                reveal = 0
                editingId = -1
            }
        }
        onHeightChanged: { if (visible) notesWidget.placePopup() }
        onWidthChanged: { if (visible) notesWidget.placePopup() }

        Rectangle {
            id: panel
            anchors.fill: parent
            radius: notesWidget.settings.popupRadius
            color: notesWidget.settings.popupColor
            border.width: 1
            border.color: notesWidget.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: notesWidget.edge === "bottom" ? Item.Bottom : notesWidget.edge === "left" ? Item.Left
                : notesWidget.edge === "right" ? Item.Right : Item.Top
            clip: true

            component PopupText: Text {
                color: notesWidget.settings.popupTextColor
                font: notesWidget.settings.popupFont
                textFormat: Text.PlainText
            }

            component IconButton: AbstractButton {
                id: iconButton
                implicitWidth: 26
                implicitHeight: 26
                hoverEnabled: true
                contentItem: PopupText {
                    text: iconButton.text
                    color: iconButton.hovered ? notesWidget.settings.popupTextColor : notesWidget.settings.popupTertiaryTextColor
                    font.family: notesWidget.settings.popupIconFont.family
                    font.weight: notesWidget.settings.popupIconFont.weight
                    font.variableAxes: notesWidget.settings.popupIconFont.variableAxes
                    font.pixelSize: notesWidget.settings.popupIconSize
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: 4
                    color: iconButton.hovered ? notesWidget.settings.popupHoverColor : "transparent"
                }
            }

            ColumnLayout {
                id: popupContent
                anchors.fill: parent
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 12
                    Layout.topMargin: 12
                    Layout.bottomMargin: 8
                    spacing: 8

                    PopupText {
                        Layout.fillWidth: true
                        text: qsTr("Notes")
                        font: notesWidget.settings.popupTitleFont
                    }

                    IconButton {
                        text: notesWidget.settings.pinIcon
                        Accessible.name: qsTr("Pin popup")
                        onClicked: popup.pinned = !popup.pinned
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.bottomMargin: 10
                    spacing: 8

                    TextField {
                        id: noteInput
                        objectName: "noteInput"
                        ContextMenu.menu: null
                        Layout.fillWidth: true
                        placeholderText: popup.editingId >= 0 ? qsTr("Edit note...") : qsTr("Write a note...")
                        onAccepted: notesWidget.submitNote()
                    }

                    Button {
                        text: popup.editingId >= 0 ? qsTr("Save") : qsTr("Add")
                        highlighted: true
                        enabled: noteInput.text.trim() !== ""
                        onClicked: notesWidget.submitNote()
                    }

                    Button {
                        visible: popup.editingId >= 0
                        text: qsTr("Cancel")
                        onClicked: {
                            popup.editingId = -1
                            noteInput.text = ""
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: notesWidget.settings.popupDividerColor
                }

                PopupText {
                    Layout.fillWidth: true
                    Layout.margins: 16
                    visible: noteList.count === 0
                    text: qsTr("No notes yet")
                    color: notesWidget.settings.popupSecondaryTextColor
                    font: notesWidget.settings.popupSmallFont
                }

                ListView {
                    id: noteList
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(contentHeight, notesWidget.settings.maxListHeight)
                    visible: count > 0
                    clip: true
                    reuseItems: true
                    topMargin: 4
                    bottomMargin: 4
                    model: service.notes
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}

                    delegate: Item {
                        id: noteRow
                        required property var modelData
                        required property int index

                        width: noteList.width
                        implicitHeight: rowLayout.implicitHeight + 16

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 16
                            anchors.rightMargin: 16
                            height: 1
                            visible: noteRow.index > 0
                            color: notesWidget.settings.popupDividerColor
                        }

                        RowLayout {
                            id: rowLayout
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 16
                            anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 6

                            Column {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                spacing: 2

                                PopupText {
                                    width: parent.width
                                    text: noteRow.modelData?.text ?? ""
                                    wrapMode: Text.Wrap
                                }

                                PopupText {
                                    width: parent.width
                                    visible: notesWidget.settings.showDateTime && (noteRow.modelData?.createdAt ?? "") !== ""
                                    text: noteRow.modelData?.createdAt ?? ""
                                    color: notesWidget.settings.popupTertiaryTextColor
                                    font: notesWidget.settings.popupSmallFont
                                }
                            }

                            IconButton {
                                text: notesWidget.settings.copyIcon
                                Accessible.name: qsTr("Copy note")
                                onClicked: if (noteRow.modelData) service.copy(noteRow.modelData.id)
                            }

                            IconButton {
                                text: notesWidget.settings.editIcon
                                Accessible.name: qsTr("Edit note")
                                onClicked: {
                                    if (!noteRow.modelData)
                                        return
                                    popup.editingId = noteRow.modelData.id
                                    noteInput.text = noteRow.modelData.text
                                    noteInput.forceActiveFocus()
                                }
                            }

                            IconButton {
                                text: notesWidget.settings.deleteIcon
                                Accessible.name: qsTr("Delete note")
                                onClicked: {
                                    if (!noteRow.modelData)
                                        return
                                    if (popup.editingId === noteRow.modelData.id) {
                                        popup.editingId = -1
                                        noteInput.text = ""
                                    }
                                    service.delete(noteRow.modelData.id)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
