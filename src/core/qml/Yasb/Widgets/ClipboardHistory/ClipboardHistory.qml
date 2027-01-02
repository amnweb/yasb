pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: clipWidget

    component Settings: QtObject {
        required property Theme theme

        property string icon: "\ue77f"
        property int iconSize: theme.bar.iconFont.pixelSize
        property int maxItems: 30
        property bool ignoreDuplicates: true
        property bool maskSensitive: true
        property bool persistHistory: false
        property bool tooltip: true
        property string hotkey: ""
        property color textColor: theme.colors.text
        property color pinnedColor: theme.colors.accent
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
        property int popupIconSize: 13
        property string pinIcon: "\ue718"
        property string deleteIcon: "\ue74d"
        property string copyIcon: "\ue8c8"
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: clipWidget.theme
    }

    readonly property string edge: bar.edge
    readonly property string stateFile: dataFolder.file("clipboard_history.json")
    property string searchQuery: ""

    readonly property QtObject service: clipWidget.bar.context.createService("ClipboardService", clipWidget)
    Binding { target: clipWidget.service; property: "objectName"; value: "service" }
    Binding { target: clipWidget.service; property: "maxItems"; value: clipWidget.settings.maxItems }
    Binding { target: clipWidget.service; property: "ignoreDuplicates"; value: clipWidget.settings.ignoreDuplicates }
    Binding { target: clipWidget.service; property: "maskSensitive"; value: clipWidget.settings.maskSensitive }

    readonly property var filteredItems: {
        const list = clipWidget.service.items || []
        const q = clipWidget.searchQuery.trim().toLowerCase()
        const out = []
        for (let i = 0; i < list.length; i++) {
            const it = list[i]
            const preview = String(it.preview || "")
            const rawText = String(it.text || "")
            if (q === "" || preview.toLowerCase().indexOf(q) !== -1 || rawText.toLowerCase().indexOf(q) !== -1) {
                out.push({ serviceIndex: i, preview: preview, pinned: Boolean(it.pinned) })
            }
        }
        return out
    }

    function loadPersistedItems() {
        if (!settings.persistHistory || stateFile === "")
            return
        const raw = FileStore.read(stateFile)
        if (!raw)
            return
        try {
            const parsed = JSON.parse(raw)
            if (Array.isArray(parsed))
                service.loadPersisted(parsed)
        } catch (_err) {
            // Ignore malformed persisted file
        }
    }

    function savePersistedItems() {
        if (!settings.persistHistory || stateFile === "")
            return
        FileStore.write(stateFile, JSON.stringify(service.items || []))
    }

    function placePopup() {
        popup.place(clipWidget, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
            return
        }
        placePopup()
        popup.open()
        searchField.forceActiveFocus()
    }

    implicitWidth: barRow.implicitWidth
    implicitHeight: barRow.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Clipboard History")
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()
    Component.onCompleted: loadPersistedItems()
    Component.onDestruction: popup.hide()

    DataFolder {
        id: dataFolder
    }

    Connections {
        target: clipWidget.service
        function onItemsChanged() {
            if (clipWidget.settings.persistHistory)
                clipWidget.savePersistedItems()
        }
    }

    Hotkey {
        keys: clipWidget.settings.hotkey
        onActivated: clipWidget.togglePopup()
    }

    Connections {
        target: clipWidget.Window.window
        function onVisibleChanged() {
            if (!clipWidget.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) clipWidget.placePopup() }
        function onYChanged() { if (popup.visible) clipWidget.placePopup() }
    }

    Row {
        id: barRow
        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            visible: clipWidget.settings.icon !== ""
            text: clipWidget.settings.icon
            textFormat: Text.PlainText
            color: clipWidget.settings.textColor
            font.family: clipWidget.settings.iconFont.family
            font.weight: clipWidget.settings.iconFont.weight
            font.variableAxes: clipWidget.settings.iconFont.variableAxes
            font.pixelSize: clipWidget.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && !clipWidget.bar.vertical
            text: String((clipWidget.service.items || []).length)
            textFormat: Text.PlainText
            color: clipWidget.settings.textColor
            font: clipWidget.settings.font
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: clipWidget.togglePopup()
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: clipWidget.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: qsTr("Clipboard History (%n item(s))", "", (clipWidget.service.items || []).length)
        x: clipWidget.edge === "left" ? clipWidget.width + 6
            : clipWidget.edge === "right" ? -implicitWidth - 6 : (clipWidget.width - implicitWidth) / 2
        y: clipWidget.bar.vertical ? (clipWidget.height - implicitHeight) / 2
            : clipWidget.edge === "bottom" ? -implicitHeight - 6 : clipWidget.height + 6
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        objectName: "popup"
        title: qsTr("Clipboard History")
        anchor: clipWidget
        font: clipWidget.settings.popupFont
        theme: clipWidget.theme
        backdropItem: panel
        width: Math.min(Math.max(260, clipWidget.settings.popupWidth), clipWidget.Screen.width - 32)
        height: Math.min(popupContent.implicitHeight, clipWidget.Screen.desktopAvailableHeight - 40)
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: clipWidget.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: clipWidget.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }
        onHeightChanged: { if (visible) clipWidget.placePopup() }
        onWidthChanged: { if (visible) clipWidget.placePopup() }

        Rectangle {
            id: panel
            anchors.fill: parent
            radius: clipWidget.settings.popupRadius
            color: clipWidget.settings.popupColor
            border.width: 1
            border.color: clipWidget.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: clipWidget.edge === "bottom" ? Item.Bottom : clipWidget.edge === "left" ? Item.Left
                : clipWidget.edge === "right" ? Item.Right : Item.Top
            clip: true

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
                        text: qsTr("Clipboard History")
                        textFormat: Text.PlainText
                        color: clipWidget.settings.popupTextColor
                        font: clipWidget.settings.popupTitleFont
                    }

                    Button {
                        text: qsTr("Clear")
                        visible: (clipWidget.service.items || []).length > 0
                        leftPadding: 8
                        rightPadding: 8
                        topPadding: 3
                        bottomPadding: 3
                        onClicked: clipWidget.service.clearUnpinned()
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: clipWidget.settings.popupDividerColor
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: 10
                    spacing: 8

                    TextField {
                        id: searchField
                        Layout.fillWidth: true
                        placeholderText: qsTr("Search clipboard...")
                        font: clipWidget.settings.popupFont
                        color: clipWidget.settings.popupTextColor
                        text: clipWidget.searchQuery
                        onTextChanged: clipWidget.searchQuery = text
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.margins: 12
                        visible: clipWidget.filteredItems.length === 0
                        text: qsTr("No clipboard items")
                        textFormat: Text.PlainText
                        horizontalAlignment: Text.AlignHCenter
                        color: clipWidget.settings.popupSecondaryTextColor
                        font: clipWidget.settings.popupFont
                    }

                    ListView {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(contentHeight, 260)
                        visible: clipWidget.filteredItems.length > 0
                        clip: true
                        reuseItems: true
                        model: clipWidget.filteredItems
                        delegate: Rectangle {
                            id: clipRow
                            required property var modelData
                            width: ListView.view.width
                            height: 36
                            radius: 6
                            color: rowArea.containsMouse ? clipWidget.settings.popupHoverColor : "transparent"

                            MouseArea {
                                id: rowArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: clipWidget.service.copyIndex(Number(clipRow.modelData.serviceIndex))
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 6
                                spacing: 4

                                Text {
                                    Layout.fillWidth: true
                                    text: String(clipRow.modelData.preview)
                                    textFormat: Text.PlainText
                                    color: clipRow.modelData.pinned ? clipWidget.settings.pinnedColor : clipWidget.settings.popupTextColor
                                    font: clipWidget.settings.popupFont
                                    elide: Text.ElideRight
                                }

                                AbstractButton {
                                    implicitWidth: 24
                                    implicitHeight: 24
                                    hoverEnabled: true
                                    leftPadding: 0
                                    rightPadding: 0
                                    topPadding: 0
                                    bottomPadding: 0
                                    onClicked: clipWidget.service.togglePin(Number(clipRow.modelData.serviceIndex))
                                    contentItem: Text {
                                        text: clipWidget.settings.pinIcon
                                        textFormat: Text.PlainText
                                        color: clipRow.modelData.pinned ? clipWidget.settings.pinnedColor : clipWidget.settings.popupSecondaryTextColor
                                        font.family: clipWidget.settings.popupIconFont.family
                                        font.weight: clipWidget.settings.popupIconFont.weight
                                        font.variableAxes: clipWidget.settings.popupIconFont.variableAxes
                                        font.pixelSize: clipWidget.settings.popupIconSize
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    background: Rectangle {
                                        radius: 4
                                        color: parent.hovered ? clipWidget.settings.popupHoverColor : "transparent"
                                    }
                                }

                                AbstractButton {
                                    implicitWidth: 24
                                    implicitHeight: 24
                                    hoverEnabled: true
                                    leftPadding: 0
                                    rightPadding: 0
                                    topPadding: 0
                                    bottomPadding: 0
                                    onClicked: clipWidget.service.removeIndex(Number(clipRow.modelData.serviceIndex))
                                    contentItem: Text {
                                        text: clipWidget.settings.deleteIcon
                                        textFormat: Text.PlainText
                                        color: clipWidget.settings.popupSecondaryTextColor
                                        font.family: clipWidget.settings.popupIconFont.family
                                        font.weight: clipWidget.settings.popupIconFont.weight
                                        font.variableAxes: clipWidget.settings.popupIconFont.variableAxes
                                        font.pixelSize: clipWidget.settings.popupIconSize
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    background: Rectangle {
                                        radius: 4
                                        color: parent.hovered ? clipWidget.settings.popupHoverColor : "transparent"
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
