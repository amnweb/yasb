pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: scratchWidget

    component Settings: QtObject {
        required property Theme theme

        property string icon: "\ue943"
        property int iconSize: theme.bar.iconFont.pixelSize
        property int maxTabs: 5
        property bool monospace: true
        property bool wordWrap: true
        property int popupWidth: 380
        property int popupHeight: 280
        property bool tooltip: true
        property string hotkey: ""
        property color textColor: theme.colors.text
        property color accentColor: theme.colors.accent
        property font font
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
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
        property font popupMonoFont
        popupMonoFont.family: theme.popup.font.family
        popupMonoFont.pixelSize: 13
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
        property string addIcon: "\ue710"
        property string closeIcon: "\ue711"
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: scratchWidget.theme
    }

    readonly property string edge: bar.edge
    readonly property string stateFile: dataFolder.file("scratchpad.json")
    property var tabs: [{ title: "Tab 1", text: "" }]
    property int currentTab: 0

    function saveTabs() {
        if (stateFile !== "")
            FileStore.write(stateFile, JSON.stringify({ currentTab: currentTab, tabs: tabs }))
    }

    function loadTabs() {
        if (stateFile === "")
            return
        const raw = FileStore.read(stateFile)
        if (!raw)
            return
        try {
            const parsed = JSON.parse(raw)
            if (parsed && Array.isArray(parsed.tabs) && parsed.tabs.length > 0) {
                tabs = parsed.tabs.slice(0, Math.max(1, settings.maxTabs))
                const idx = Number(parsed.currentTab || 0)
                currentTab = Math.max(0, Math.min(tabs.length - 1, idx))
            }
        } catch (_err) {
            tabs = [{ title: "Tab 1", text: "" }]
            currentTab = 0
        }
    }

    function addTab(title: string) {
        if (tabs.length >= Math.max(1, settings.maxTabs))
            return
        const label = (title && title.trim() !== "") ? title.trim() : ("Tab " + (tabs.length + 1))
        const copy = tabs.slice()
        copy.push({ title: label, text: "" })
        tabs = copy
        currentTab = tabs.length - 1
        saveTabs()
    }

    function removeTab(index: int) {
        if (tabs.length <= 1 || index < 0 || index >= tabs.length)
            return
        const copy = tabs.slice()
        copy.splice(index, 1)
        tabs = copy
        if (currentTab >= tabs.length)
            currentTab = tabs.length - 1
        saveTabs()
    }

    function selectTab(index: int) {
        if (index >= 0 && index < tabs.length) {
            currentTab = index
            saveTimer.restart()
        }
    }

    function setTabText(index: int, value: string) {
        if (index < 0 || index >= tabs.length)
            return
        if (tabs[index].text === value)
            return
        const copy = tabs.slice()
        copy[index] = { title: copy[index].title, text: value }
        tabs = copy
        saveTimer.restart()
    }

    function placePopup() {
        popup.place(scratchWidget, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            saveTabs()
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
    Accessible.name: qsTr("Scratchpad")
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()
    Component.onCompleted: loadTabs()
    Component.onDestruction: {
        saveTabs()
        popup.hide()
    }

    DataFolder {
        id: dataFolder
    }

    Timer {
        id: saveTimer
        interval: 400
        repeat: false
        onTriggered: scratchWidget.saveTabs()
    }

    Hotkey {
        keys: scratchWidget.settings.hotkey
        onActivated: scratchWidget.togglePopup()
    }

    Connections {
        target: scratchWidget.Window.window
        function onVisibleChanged() {
            if (!scratchWidget.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) scratchWidget.placePopup() }
        function onYChanged() { if (popup.visible) scratchWidget.placePopup() }
    }

    Row {
        id: barRow
        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            visible: scratchWidget.settings.icon !== ""
            text: scratchWidget.settings.icon
            textFormat: Text.PlainText
            color: scratchWidget.settings.textColor
            font.family: scratchWidget.settings.iconFont.family
            font.weight: scratchWidget.settings.iconFont.weight
            font.variableAxes: scratchWidget.settings.iconFont.variableAxes
            font.pixelSize: scratchWidget.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && !scratchWidget.bar.vertical
            text: String(scratchWidget.tabs[scratchWidget.currentTab]?.title || qsTr("Scratchpad"))
            textFormat: Text.PlainText
            color: scratchWidget.settings.textColor
            font: scratchWidget.settings.font
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: scratchWidget.togglePopup()
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: scratchWidget.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: qsTr("Scratchpad (%n tab(s))", "", scratchWidget.tabs.length)
        x: scratchWidget.edge === "left" ? scratchWidget.width + 6
            : scratchWidget.edge === "right" ? -implicitWidth - 6 : (scratchWidget.width - implicitWidth) / 2
        y: scratchWidget.bar.vertical ? (scratchWidget.height - implicitHeight) / 2
            : scratchWidget.edge === "bottom" ? -implicitHeight - 6 : scratchWidget.height + 6
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        objectName: "popup"
        title: qsTr("Scratchpad")
        anchor: scratchWidget
        font: scratchWidget.settings.popupFont
        theme: scratchWidget.theme
        backdropItem: panel
        width: Math.min(Math.max(280, scratchWidget.settings.popupWidth), scratchWidget.Screen.width - 32)
        height: Math.min(Math.max(200, scratchWidget.settings.popupHeight), scratchWidget.Screen.desktopAvailableHeight - 40)
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: scratchWidget.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: scratchWidget.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible) {
                reveal = 0
                scratchWidget.saveTabs()
            }
        }
        onHeightChanged: { if (visible) scratchWidget.placePopup() }
        onWidthChanged: { if (visible) scratchWidget.placePopup() }

        Rectangle {
            id: panel
            anchors.fill: parent
            radius: scratchWidget.settings.popupRadius
            color: scratchWidget.settings.popupColor
            border.width: 1
            border.color: scratchWidget.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: scratchWidget.edge === "bottom" ? Item.Bottom : scratchWidget.edge === "left" ? Item.Left
                : scratchWidget.edge === "right" ? Item.Right : Item.Top
            clip: true

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    Layout.rightMargin: 8
                    Layout.topMargin: 8
                    Layout.bottomMargin: 6
                    spacing: 4

                    ListView {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 28
                        orientation: ListView.Horizontal
                        spacing: 4
                        clip: true
                        model: scratchWidget.tabs
                        delegate: Rectangle {
                            id: tabChip
                            required property var modelData
                            required property int index
                            height: 28
                            width: tabRow.implicitWidth + 14
                            radius: 5
                            color: tabChip.index === scratchWidget.currentTab
                                ? scratchWidget.settings.popupHoverColor
                                : (tabArea.containsMouse ? scratchWidget.settings.popupHoverColor : "transparent")
                            border.width: tabChip.index === scratchWidget.currentTab ? 1 : 0
                            border.color: scratchWidget.settings.accentColor

                            MouseArea {
                                id: tabArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: scratchWidget.selectTab(tabChip.index)
                            }

                            RowLayout {
                                id: tabRow
                                anchors.centerIn: parent
                                spacing: 4

                                Text {
                                    text: String(tabChip.modelData.title)
                                    textFormat: Text.PlainText
                                    color: tabChip.index === scratchWidget.currentTab
                                        ? scratchWidget.settings.popupTextColor
                                        : scratchWidget.settings.popupSecondaryTextColor
                                    font: scratchWidget.settings.popupSmallFont
                                }

                                AbstractButton {
                                    implicitWidth: 16
                                    implicitHeight: 16
                                    visible: scratchWidget.tabs.length > 1
                                    hoverEnabled: true
                                    leftPadding: 0
                                    rightPadding: 0
                                    topPadding: 0
                                    bottomPadding: 0
                                    onClicked: scratchWidget.removeTab(tabChip.index)
                                    contentItem: Text {
                                        text: scratchWidget.settings.closeIcon
                                        textFormat: Text.PlainText
                                        color: scratchWidget.settings.popupSecondaryTextColor
                                        font.family: scratchWidget.settings.popupIconFont.family
                                        font.weight: scratchWidget.settings.popupIconFont.weight
                                        font.variableAxes: scratchWidget.settings.popupIconFont.variableAxes
                                        font.pixelSize: 9
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    background: Rectangle {
                                        radius: 3
                                        color: parent.hovered ? scratchWidget.settings.popupDividerColor : "transparent"
                                    }
                                }
                            }
                        }
                    }

                    AbstractButton {
                        implicitWidth: 26
                        implicitHeight: 26
                        visible: scratchWidget.tabs.length < scratchWidget.settings.maxTabs
                        hoverEnabled: true
                        leftPadding: 0
                        rightPadding: 0
                        topPadding: 0
                        bottomPadding: 0
                        onClicked: scratchWidget.addTab("")
                        contentItem: Text {
                            text: scratchWidget.settings.addIcon
                            textFormat: Text.PlainText
                            color: scratchWidget.settings.popupTextColor
                            font.family: scratchWidget.settings.popupIconFont.family
                            font.weight: scratchWidget.settings.popupIconFont.weight
                            font.variableAxes: scratchWidget.settings.popupIconFont.variableAxes
                            font.pixelSize: scratchWidget.settings.popupIconSize
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            radius: 4
                            color: parent.hovered ? scratchWidget.settings.popupHoverColor : "transparent"
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: scratchWidget.settings.popupDividerColor
                }

                Loader {
                    id: editorLoader
                    objectName: "editorLoader"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.margins: 8
                    active: popup.visible
                    sourceComponent: ScrollView {
                        TextArea {
                            text: String(scratchWidget.tabs[scratchWidget.currentTab]?.text || "")
                            wrapMode: scratchWidget.settings.wordWrap ? TextEdit.Wrap : TextEdit.NoWrap
                            font: scratchWidget.settings.monospace ? scratchWidget.settings.popupMonoFont : scratchWidget.settings.popupFont
                            color: scratchWidget.settings.popupTextColor
                            placeholderText: qsTr("Write notes or snippets...")
                            onTextChanged: scratchWidget.setTabText(scratchWidget.currentTab, text)
                        }
                    }
                }
            }
        }
    }
}
