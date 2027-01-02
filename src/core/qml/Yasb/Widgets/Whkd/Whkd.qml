pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: whkd

    component Settings: QtObject {
        required property Theme theme

        property string configPath: ""
        property string pipeName: "\\\\.\\pipe\\whkd"
        property string label: "{mode}"
        property string defaultModeLabel: "WHKD"
        property bool showMode: true
        property string icon: "\ue765"
        property int iconSize: theme.bar.iconFont.pixelSize
        property bool tooltip: true
        property var specialKeys: ({
            "lwin": "Win",
            "rwin": "Win",
            "ctrl": "Ctrl",
            "lctrl": "Ctrl",
            "rctrl": "Ctrl",
            "alt": "Alt",
            "lalt": "Alt",
            "ralt": "Alt",
            "shift": "Shift",
            "lshift": "Shift",
            "rshift": "Shift"
        })
        property int popupWidth: 460
        property string popupAlignment: "center"
        property int maxListHeight: 420
        property color accentColor: theme.colors.accent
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
        property color popupControlColor: theme.colors.control
        property color popupControlBorderColor: theme.colors.controlBorder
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
        property font sectionFont
        sectionFont.family: theme.popup.font.family
        sectionFont.pixelSize: 13
        sectionFont.weight: 600
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: whkd.theme
    }

    property string filterText: ""
    property bool popupActive: false
    readonly property bool dark: theme.dark
    readonly property string edge: bar.edge
    readonly property string modeLabel: service.activeMode || settings.defaultModeLabel
    readonly property string text: settings.showMode
        ? settings.label.replace(/\{mode\}/g, modeLabel)
        : ""
    readonly property var filteredBindings: {
        const query = filterText.trim().toLowerCase()
        if (!query)
            return service.keybindings
        return service.keybindings.filter(entry => {
            if (entry.isHeader)
                return entry.header.toLowerCase().includes(query)
            return entry.keys.toLowerCase().includes(query)
                || entry.command.toLowerCase().includes(query)
                || entry.section.toLowerCase().includes(query)
        })
    }

    function friendlyKey(token: string): string {
        const lower = token.trim().toLowerCase()
        return settings.specialKeys[lower] ?? token.trim()
    }

    function keyParts(keys: string): var {
        if (!keys)
            return []
        return keys.split("+").map(part => part.trim()).filter(part => part !== "")
    }

    function placePopup() {
        popup.place(whkd, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
        } else {
            popupActive = true
            filterText = ""
            service.reload()
            placePopup()
            popup.open()
        }
    }

    implicitWidth: barRow.implicitWidth
    implicitHeight: barRow.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("WHKD Keybindings (%1)").arg(modeLabel)
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()

    Component.onDestruction: {
        popup.hide()
        service.stop()
    }

    readonly property QtObject service: whkd.bar.context.createService("WhkdService", whkd)
    Binding { target: whkd.service; property: "configPath"; value: whkd.settings.configPath }
    Binding { target: whkd.service; property: "pipeName"; value: whkd.settings.pipeName }

    Connections {
        target: whkd.Window.window
        function onVisibleChanged() {
            if (!whkd.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) whkd.placePopup() }
        function onYChanged() { if (popup.visible) whkd.placePopup() }
    }

    Row {
        id: barRow
        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            visible: whkd.settings.icon !== ""
            text: whkd.settings.icon
            textFormat: Text.PlainText
            color: service.activeMode && service.activeMode !== "default"
                ? whkd.settings.accentColor : whkd.settings.textColor
            font.family: whkd.settings.iconFont.family
            font.weight: whkd.settings.iconFont.weight
            font.variableAxes: whkd.settings.iconFont.variableAxes
            font.pixelSize: whkd.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && (!whkd.bar.vertical || whkd.settings.icon === "")
            text: whkd.text
            textFormat: Text.PlainText
            color: whkd.settings.textColor
            font: whkd.settings.font
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: whkd.togglePopup()
    }

    ToolTip {
        popupType: Popup.Window
        visible: whkd.settings.tooltip && mouse.containsMouse && !popup.visible
        delay: 400
        text: visible
            ? (service.connected
                ? qsTr("WHKD mode: %1").arg(whkd.modeLabel)
                : qsTr("WHKD Keybindings (%1)").arg(service.keybindings.length))
            : ""
        x: whkd.edge === "left" ? whkd.width + 6 : whkd.edge === "right" ? -implicitWidth - 6 : (whkd.width - implicitWidth) / 2
        y: whkd.bar.vertical ? (whkd.height - implicitHeight) / 2 : whkd.edge === "bottom" ? -implicitHeight - 6 : whkd.height + 6
    }

    Connections {
        target: popup
        function onHeightChanged() { if (popup.visible) whkd.placePopup() }
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        objectName: "menu"
        title: qsTr("WHKD Keybindings")
        anchor: whkd
        font: whkd.settings.popupFont
        theme: whkd.theme
        backdropItem: panel
        width: whkd.settings.popupWidth
        height: Math.min(contentCol.implicitHeight, whkd.Screen.desktopAvailableHeight - 40)
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: whkd.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: whkd.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible) {
                reveal = 0
                whkd.popupActive = false
            }
        }

        Rectangle {
            id: panel
            anchors.fill: parent
            radius: whkd.settings.popupRadius
            color: whkd.settings.popupColor
            border.width: 1
            border.color: whkd.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            clip: true

            ColumnLayout {
                id: contentCol
                width: parent.width
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 16
                    spacing: 8

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("WHKD Keybindings")
                        font: whkd.settings.popupTitleFont
                        color: whkd.settings.popupTextColor
                    }

                    Rectangle {
                        visible: service.activeMode !== ""
                        radius: 4
                        color: whkd.settings.accentColor
                        implicitWidth: modeBadge.implicitWidth + 12
                        implicitHeight: modeBadge.implicitHeight + 6

                        Label {
                            id: modeBadge
                            anchors.centerIn: parent
                            text: service.activeMode
                            font: whkd.settings.popupSmallFont
                            color: whkd.theme.colors.textOnAccent
                        }
                    }

                    Button {
                        visible: service.configExists
                        text: qsTr("Edit Config")
                        onClicked: service.openConfig()
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: whkd.settings.popupDividerColor
                }

                TextField {
                    id: filterField
                    objectName: "filterField"
                    Layout.fillWidth: true
                    Layout.margins: 12
                    placeholderText: qsTr("Filter keybindings...")
                    text: whkd.filterText
                    onTextChanged: whkd.filterText = text
                }

                Label {
                    visible: !service.configExists
                    Layout.fillWidth: true
                    Layout.margins: 16
                    wrapMode: Text.Wrap
                    text: qsTr("whkdrc not found at %1").arg(service.resolvedConfigPath)
                    font: whkd.settings.popupSmallFont
                    color: whkd.settings.popupSecondaryTextColor
                }

                ListView {
                    id: listView
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(contentHeight, whkd.settings.maxListHeight)
                    Layout.leftMargin: 12
                    Layout.rightMargin: 12
                    Layout.bottomMargin: 12
                    clip: true
                    spacing: 6
                    visible: service.configExists
                    model: whkd.popupActive && service.configExists ? whkd.filteredBindings : []

                    delegate: Item {
                        id: rowItem
                        required property var modelData
                        width: listView.width
                        implicitHeight: modelData.isHeader ? headerLbl.implicitHeight + 8 : bindCard.implicitHeight

                        Label {
                            id: headerLbl
                            visible: rowItem.modelData.isHeader
                            width: parent.width
                            topPadding: 6
                            text: rowItem.modelData.header
                            font: whkd.settings.sectionFont
                            color: whkd.settings.popupSecondaryTextColor
                        }

                        Rectangle {
                            id: bindCard
                            visible: !rowItem.modelData.isHeader
                            width: parent.width
                            implicitHeight: bindRow.implicitHeight + 12
                            radius: 6
                            color: whkd.settings.popupCardColor
                            border.width: 1
                            border.color: whkd.settings.popupCardBorderColor

                            RowLayout {
                                id: bindRow
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 8

                                Flow {
                                    Layout.preferredWidth: Math.min(implicitWidth, 180)
                                    spacing: 4

                                    Repeater {
                                        model: whkd.keyParts(rowItem.modelData.keys)

                                        delegate: Rectangle {
                                            required property string modelData
                                            radius: 4
                                            color: whkd.settings.popupControlColor
                                            border.width: 1
                                            border.color: whkd.settings.popupControlBorderColor
                                            implicitWidth: keyLbl.implicitWidth + 10
                                            implicitHeight: keyLbl.implicitHeight + 6

                                            Label {
                                                id: keyLbl
                                                anchors.centerIn: parent
                                                text: whkd.friendlyKey(parent.modelData)
                                                font: whkd.settings.popupSmallFont
                                                color: whkd.settings.popupTextColor
                                            }
                                        }
                                    }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: rowItem.modelData.command
                                    font: whkd.settings.popupFont
                                    color: whkd.settings.popupTextColor
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
