pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: shelfWidget

    component Settings: QtObject {
        required property Theme theme

        property string icon: "\ue8b7"
        property int iconSize: theme.bar.iconFont.pixelSize
        property int maxItems: 20
        property bool autoOpenOnDrag: true
        property bool clearOnRestart: false
        property bool showItemCount: true
        property bool tooltip: true
        property string hotkey: ""
        property color textColor: theme.colors.text
        property color dropHighlightColor: theme.colors.accent
        property font font
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
        property int popupWidth: 340
        property string popupAlignment: "center"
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
        popupSmallFont.pixelSize: 11
        property font popupTitleFont
        popupTitleFont.family: theme.popup.font.family
        popupTitleFont.pixelSize: 16
        popupTitleFont.weight: 600
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
        property int popupIconSize: 14
        property string deleteIcon: "\ue74d"
        property string closeIcon: "\ue711"
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: shelfWidget.theme
    }

    readonly property string edge: bar.edge
    readonly property string stateFile: dataFolder.file("shelf.json")
    property var items: []
    property bool dragActive: false

    function saveShelf() {
        if (stateFile !== "")
            FileStore.write(stateFile, JSON.stringify(items))
    }

    function loadShelf() {
        if (settings.clearOnRestart) {
            items = []
            return
        }
        if (stateFile === "")
            return
        const raw = FileStore.read(stateFile)
        if (!raw)
            return
        try {
            const parsed = JSON.parse(raw)
            if (Array.isArray(parsed))
                items = parsed.slice(0, Math.max(1, settings.maxItems))
        } catch (_err) {
            items = []
        }
    }

    function labelForValue(value: string): string {
        const cleaned = String(value || "").trim()
        const parts = cleaned.split(/[\\/]/)
        const tail = parts[parts.length - 1]
        return tail !== "" ? tail : cleaned
    }

    function addItem(value: string) {
        const trimmed = String(value || "").trim()
        if (trimmed === "")
            return
        const entry = {
            value: trimmed,
            label: labelForValue(trimmed),
            isUrl: /^https?:\/\//i.test(trimmed) || /^file:\/\//i.test(trimmed)
        }
        const next = [entry].concat(items.filter(it => it.value !== trimmed))
        items = next.slice(0, Math.max(1, settings.maxItems))
        saveShelf()
    }

    function removeItem(index: int) {
        if (index < 0 || index >= items.length)
            return
        const copy = items.slice()
        copy.splice(index, 1)
        items = copy
        saveShelf()
    }

    function clearItems() {
        items = []
        saveShelf()
    }

    function copyText(value: string) {
        clipboardHelper.text = value
        clipboardHelper.selectAll()
        clipboardHelper.copy()
    }

    function activateItem(entry: var) {
        const val = String(entry.value || "")
        if (entry.isUrl)
            Qt.openUrlExternally(val)
        else
            copyText(val)
    }

    function ingestDrop(drop: DragEvent) {
        if (drop.hasUrls && drop.urls.length > 0) {
            for (let i = 0; i < drop.urls.length; i++)
                addItem(String(drop.urls[i]))
        } else if (drop.hasText && drop.text.trim() !== "") {
            addItem(drop.text)
        }
        drop.acceptProposedAction()
    }

    function placePopup() {
        popup.place(shelfWidget, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
            return
        }
        placePopup()
        popup.open()
    }

    implicitWidth: barRow.implicitWidth
    implicitHeight: barRow.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Dropshelf")
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()
    Component.onCompleted: loadShelf()
    Component.onDestruction: popup.hide()

    DataFolder {
        id: dataFolder
    }

    TextInput {
        id: clipboardHelper
        visible: false
    }

    Hotkey {
        keys: shelfWidget.settings.hotkey
        onActivated: shelfWidget.togglePopup()
    }

    Connections {
        target: shelfWidget.Window.window
        function onVisibleChanged() {
            if (!shelfWidget.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) shelfWidget.placePopup() }
        function onYChanged() { if (popup.visible) shelfWidget.placePopup() }
    }

    DropArea {
        anchors.fill: parent
        onEntered: {
            shelfWidget.dragActive = true
            if (shelfWidget.settings.autoOpenOnDrag && !popup.visible) {
                shelfWidget.placePopup()
                popup.open()
            }
        }
        onExited: shelfWidget.dragActive = false
        onDropped: drop => {
            shelfWidget.dragActive = false
            shelfWidget.ingestDrop(drop)
        }
    }

    Row {
        id: barRow
        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            visible: shelfWidget.settings.icon !== ""
            text: shelfWidget.settings.icon
            textFormat: Text.PlainText
            color: shelfWidget.dragActive ? shelfWidget.settings.dropHighlightColor : shelfWidget.settings.textColor
            font.family: shelfWidget.settings.iconFont.family
            font.weight: shelfWidget.settings.iconFont.weight
            font.variableAxes: shelfWidget.settings.iconFont.variableAxes
            font.pixelSize: shelfWidget.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: shelfWidget.settings.showItemCount && !shelfWidget.bar.vertical
            text: String(shelfWidget.items.length)
            textFormat: Text.PlainText
            color: shelfWidget.dragActive ? shelfWidget.settings.dropHighlightColor : shelfWidget.settings.textColor
            font: shelfWidget.settings.font
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: shelfWidget.togglePopup()
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: shelfWidget.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: shelfWidget.items.length === 0
            ? qsTr("Dropshelf (empty)")
            : qsTr("Dropshelf (%n item(s))", "", shelfWidget.items.length)
        x: shelfWidget.edge === "left" ? shelfWidget.width + 6
            : shelfWidget.edge === "right" ? -implicitWidth - 6 : (shelfWidget.width - implicitWidth) / 2
        y: shelfWidget.bar.vertical ? (shelfWidget.height - implicitHeight) / 2
            : shelfWidget.edge === "bottom" ? -implicitHeight - 6 : shelfWidget.height + 6
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        objectName: "popup"
        title: qsTr("Dropshelf")
        anchor: shelfWidget
        font: shelfWidget.settings.popupFont
        theme: shelfWidget.theme
        backdropItem: panel
        width: Math.min(Math.max(260, shelfWidget.settings.popupWidth), shelfWidget.Screen.width - 32)
        height: Math.min(popupContent.implicitHeight, shelfWidget.Screen.desktopAvailableHeight - 40)
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: shelfWidget.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: shelfWidget.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }
        onHeightChanged: { if (visible) shelfWidget.placePopup() }
        onWidthChanged: { if (visible) shelfWidget.placePopup() }

        Rectangle {
            id: panel
            anchors.fill: parent
            radius: shelfWidget.settings.popupRadius
            color: shelfWidget.settings.popupColor
            border.width: popupDrop.containsDrag ? 2 : 1
            border.color: popupDrop.containsDrag ? shelfWidget.settings.dropHighlightColor : shelfWidget.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: shelfWidget.edge === "bottom" ? Item.Bottom : shelfWidget.edge === "left" ? Item.Left
                : shelfWidget.edge === "right" ? Item.Right : Item.Top
            clip: true

            DropArea {
                id: popupDrop
                anchors.fill: parent
                onDropped: drop => shelfWidget.ingestDrop(drop)
            }

            ColumnLayout {
                id: popupContent
                width: parent.width
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 14
                    Layout.rightMargin: 10
                    Layout.topMargin: 12
                    Layout.bottomMargin: 8

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Dropshelf")
                        textFormat: Text.PlainText
                        color: shelfWidget.settings.popupTextColor
                        font: shelfWidget.settings.popupTitleFont
                    }

                    AbstractButton {
                        implicitWidth: 26
                        implicitHeight: 26
                        visible: shelfWidget.items.length > 0
                        hoverEnabled: true
                        leftPadding: 0
                        rightPadding: 0
                        topPadding: 0
                        bottomPadding: 0
                        onClicked: shelfWidget.clearItems()
                        contentItem: Text {
                            text: shelfWidget.settings.deleteIcon
                            textFormat: Text.PlainText
                            color: shelfWidget.settings.popupSecondaryTextColor
                            font.family: shelfWidget.settings.popupIconFont.family
                            font.weight: shelfWidget.settings.popupIconFont.weight
                            font.variableAxes: shelfWidget.settings.popupIconFont.variableAxes
                            font.pixelSize: shelfWidget.settings.popupIconSize
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            radius: 4
                            color: parent.hovered ? shelfWidget.settings.popupHoverColor : "transparent"
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: shelfWidget.settings.popupDividerColor
                }

                Text {
                    Layout.fillWidth: true
                    Layout.margins: 18
                    visible: shelfWidget.items.length === 0
                    text: qsTr("Drag files, links, or text here to stage them.")
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    color: popupDrop.containsDrag ? shelfWidget.settings.dropHighlightColor : shelfWidget.settings.popupSecondaryTextColor
                    font: shelfWidget.settings.popupFont
                }

                ListView {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(contentHeight, 260)
                    Layout.margins: 8
                    visible: shelfWidget.items.length > 0
                    clip: true
                    reuseItems: true
                    model: shelfWidget.items
                    delegate: Rectangle {
                        id: shelfRow
                        required property var modelData
                        required property int index
                        width: ListView.view.width
                        height: 36
                        radius: 6
                        color: rowArea.containsMouse ? shelfWidget.settings.popupHoverColor : "transparent"

                        MouseArea {
                            id: rowArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: shelfWidget.activateItem(shelfRow.modelData)
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 6
                            spacing: 6

                            Text {
                                Layout.fillWidth: true
                                text: String(shelfRow.modelData.label)
                                textFormat: Text.PlainText
                                color: shelfWidget.settings.popupTextColor
                                font: shelfWidget.settings.popupFont
                                elide: Text.ElideMiddle
                            }

                            AbstractButton {
                                implicitWidth: 24
                                implicitHeight: 24
                                hoverEnabled: true
                                leftPadding: 0
                                rightPadding: 0
                                topPadding: 0
                                bottomPadding: 0
                                onClicked: shelfWidget.removeItem(shelfRow.index)
                                contentItem: Text {
                                    text: shelfWidget.settings.closeIcon
                                    textFormat: Text.PlainText
                                    color: shelfWidget.settings.popupSecondaryTextColor
                                    font.family: shelfWidget.settings.popupIconFont.family
                                    font.weight: shelfWidget.settings.popupIconFont.weight
                                    font.variableAxes: shelfWidget.settings.popupIconFont.variableAxes
                                    font.pixelSize: 11
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                background: Rectangle {
                                    radius: 4
                                    color: parent.hovered ? shelfWidget.settings.popupHoverColor : "transparent"
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
