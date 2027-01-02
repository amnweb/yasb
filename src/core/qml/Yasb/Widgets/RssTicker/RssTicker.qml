pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: rssTicker

    component Settings: QtObject {
        required property Theme theme

        property string icon: "\ue701"
        property int iconSize: theme.bar.iconFont.pixelSize
        property list<string> feeds: []
        property int refreshMinutes: 30
        property int maxItemsPerFeed: 10
        property bool showUnreadBadge: true
        property bool tooltip: true
        property int popupWidth: 380
        property int maxListHeight: 360
        property string popupAlignment: "center"
        property color textColor: theme.colors.text
        property color unreadColor: theme.colors.accent
        property color readColor: theme.colors.textSecondary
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
        property color popupCardColor: theme.colors.card
        property color popupCardBorderColor: theme.colors.cardBorder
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
        property string refreshIcon: "\ue72c"
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: rssTicker.theme
    }
    readonly property QtObject service: (rssTicker.bar.context
        ? rssTicker.bar.context.createService("RssFeedService", rssTicker)
        : Environment.createService("RssFeedService", rssTicker))

    readonly property string edge: bar.edge
    property var readKeys: ({})
    readonly property var feedItems: service ? service.items : []
    readonly property int unreadCount: {
        const items = feedItems
        const map = readKeys
        let n = 0
        for (let i = 0; i < items.length; i++) {
            const key = itemKey(items[i])
            if (!map[key])
                n++
        }
        return n
    }

    function itemKey(entry: var): string {
        return (entry && entry.link && entry.link !== "") ? entry.link : (entry ? entry.title || "" : "")
    }

    function loadReadState() {
        const path = dataFolder.file("read.json")
        if (!path)
            return
        try {
            const parsed = JSON.parse(FileStore.read(path) || "{}")
            if (parsed && typeof parsed === "object")
                readKeys = parsed
        } catch (e) {
            readKeys = ({})
        }
    }

    function saveReadState() {
        const path = dataFolder.file("read.json")
        if (!path)
            return
        FileStore.write(path, JSON.stringify(readKeys))
    }

    function markRead(entry: var) {
        const key = itemKey(entry)
        if (!key)
            return
        const next = Object.assign({}, readKeys)
        next[key] = true
        readKeys = next
        saveReadState()
    }

    function markAllRead() {
        const next = Object.assign({}, readKeys)
        const items = feedItems
        for (let i = 0; i < items.length; i++) {
            const key = itemKey(items[i])
            if (key)
                next[key] = true
        }
        readKeys = next
        saveReadState()
    }

    function openEntry(entry: var) {
        markRead(entry)
        const url = entry && entry.link ? String(entry.link) : ""
        if (url.startsWith("https://") || url.startsWith("http://"))
            Qt.openUrlExternally(url)
    }

    function placePopup() {
        popup.place(rssTicker, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
        } else {
            placePopup()
            popup.open()
        }
    }

    implicitWidth: barRow.implicitWidth
    implicitHeight: barRow.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("RSS feeds, %1 unread").arg(unreadCount)
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()

    Component.onCompleted: loadReadState()
    Component.onDestruction: popup.hide()

    DataFolder {
        id: dataFolder
    }

    Binding {
        target: rssTicker.service
        property: "feeds"
        value: rssTicker.settings.feeds
        when: rssTicker.service !== null
    }

    Binding {
        target: rssTicker.service
        property: "refreshMinutes"
        value: rssTicker.settings.refreshMinutes
        when: rssTicker.service !== null
    }

    Binding {
        target: rssTicker.service
        property: "maxItemsPerFeed"
        value: rssTicker.settings.maxItemsPerFeed
        when: rssTicker.service !== null
    }

    Binding {
        target: rssTicker.service
        property: "active"
        value: rssTicker.visible
        when: rssTicker.service !== null
    }

    Connections {
        target: rssTicker.Window.window
        function onVisibleChanged() {
            if (!rssTicker.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) rssTicker.placePopup() }
        function onYChanged() { if (popup.visible) rssTicker.placePopup() }
    }

    Connections {
        target: popup
        function onHeightChanged() { if (popup.visible) rssTicker.placePopup() }
    }

    Row {
        id: barRow

        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: rssTicker.settings.icon
            textFormat: Text.PlainText
            color: rssTicker.unreadCount > 0 ? rssTicker.settings.unreadColor : rssTicker.settings.textColor
            font.family: rssTicker.settings.iconFont.family
            font.weight: rssTicker.settings.iconFont.weight
            font.variableAxes: rssTicker.settings.iconFont.variableAxes
            font.pixelSize: rssTicker.settings.iconSize
        }

        Label {
            id: label

            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: !rssTicker.bar.vertical
            text: rssTicker.settings.showUnreadBadge && rssTicker.unreadCount > 0
                ? String(rssTicker.unreadCount)
                : qsTr("RSS")
            textFormat: Text.PlainText
            color: rssTicker.unreadCount > 0 ? rssTicker.settings.unreadColor : rssTicker.settings.textColor
            font: rssTicker.settings.font
        }
    }

    MouseArea {
        id: mouseArea

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: rssTicker.togglePopup()
    }

    ToolTip {
        popupType: Popup.Window
        visible: rssTicker.settings.tooltip && mouseArea.containsMouse && !popup.visible
        delay: 400
        text: qsTr("RSS Reader (%1 unread)").arg(rssTicker.unreadCount)
        x: rssTicker.edge === "left" ? rssTicker.width + rssTicker.settings.popupGap
            : rssTicker.edge === "right" ? -implicitWidth - rssTicker.settings.popupGap
            : (rssTicker.width - implicitWidth) / 2
        y: rssTicker.bar.vertical ? (rssTicker.height - implicitHeight) / 2
            : rssTicker.edge === "bottom" ? -implicitHeight - rssTicker.settings.popupGap
            : rssTicker.height + rssTicker.settings.popupGap
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        title: qsTr("RSS Reader")
        width: rssTicker.settings.popupWidth
        height: popupContent.implicitHeight
        anchor: rssTicker
        font: rssTicker.settings.popupFont
        theme: rssTicker.theme
        backdropItem: surface
        enter: NumberAnimation {
            target: popup
            property: "reveal"
            to: 1
            duration: rssTicker.settings.popupOpenDuration
            easing.type: Easing.OutCubic
        }
        exit: NumberAnimation {
            target: popup
            property: "reveal"
            to: 0
            duration: rssTicker.settings.popupCloseDuration
            easing.type: Easing.InCubic
        }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }

        Rectangle {
            id: surface

            anchors.fill: parent
            radius: rssTicker.settings.popupRadius
            color: rssTicker.settings.popupColor
            border.width: 1
            border.color: rssTicker.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.9 + popup.reveal * 0.1
            transformOrigin: rssTicker.edge === "bottom" ? Item.Bottom
                : rssTicker.edge === "left" ? Item.Left
                : rssTicker.edge === "right" ? Item.Right : Item.Top

            ColumnLayout {
                id: popupContent

                width: parent.width
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 12
                    Layout.topMargin: 12
                    Layout.bottomMargin: 10
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("RSS Reader")
                        textFormat: Text.PlainText
                        color: rssTicker.settings.popupTextColor
                        font: rssTicker.settings.popupTitleFont
                    }

                    Button {
                        visible: rssTicker.unreadCount > 0
                        text: qsTr("Mark all read")
                        leftPadding: 10
                        rightPadding: 10
                        topPadding: 4
                        bottomPadding: 4
                        onClicked: rssTicker.markAllRead()
                    }

                    Item {
                        implicitWidth: 28
                        implicitHeight: 28
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Refresh")
                        Accessible.onPressAction: { if (rssTicker.service) rssTicker.service.refresh() }

                        Rectangle {
                            anchors.fill: parent
                            radius: 4
                            color: refreshArea.containsMouse ? rssTicker.settings.popupHoverColor : "transparent"
                        }

                        Text {
                            anchors.centerIn: parent
                            text: rssTicker.settings.refreshIcon
                            textFormat: Text.PlainText
                            color: rssTicker.settings.popupTextColor
                            font.family: rssTicker.settings.popupIconFont.family
                            font.weight: rssTicker.settings.popupIconFont.weight
                            font.variableAxes: rssTicker.settings.popupIconFont.variableAxes
                            font.pixelSize: 13
                        }

                        MouseArea {
                            id: refreshArea

                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: { if (rssTicker.service) rssTicker.service.refresh() }
                        }
                    }
                }

                LoadingLine {
                    Layout.fillWidth: true
                    running: rssTicker.service ? rssTicker.service.loading : false
                    trackColor: rssTicker.settings.popupDividerColor
                }

                Text {
                    visible: rssTicker.service !== null && rssTicker.service.error !== ""
                    Layout.fillWidth: true
                    Layout.margins: 12
                    wrapMode: Text.Wrap
                    text: rssTicker.service ? rssTicker.service.error : ""
                    textFormat: Text.PlainText
                    color: rssTicker.settings.popupSecondaryTextColor
                    font: rssTicker.settings.popupSmallFont
                }

                Text {
                    visible: rssTicker.feedItems.length === 0
                    Layout.fillWidth: true
                    Layout.margins: 16
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: rssTicker.settings.feeds.length === 0
                        ? qsTr("Add feed URLs in settings.")
                        : qsTr("No feed items yet.")
                    textFormat: Text.PlainText
                    color: rssTicker.settings.popupSecondaryTextColor
                    font: rssTicker.settings.popupFont
                }

                ListView {
                    visible: rssTicker.feedItems.length > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: 12
                    Layout.rightMargin: 12
                    Layout.topMargin: 8
                    Layout.bottomMargin: 12
                    implicitHeight: Math.min(contentHeight, rssTicker.settings.maxListHeight)
                    clip: true
                    reuseItems: true
                    spacing: 6
                    model: rssTicker.feedItems

                    delegate: Rectangle {
                        id: entryDelegate

                        required property var modelData
                        readonly property bool isRead: Boolean(rssTicker.readKeys[rssTicker.itemKey(modelData)])

                        width: ListView.view.width
                        implicitHeight: entryCol.implicitHeight + 14
                        radius: 6
                        color: entryArea.containsMouse
                            ? rssTicker.settings.popupHoverColor
                            : rssTicker.settings.popupCardColor
                        border.width: 1
                        border.color: rssTicker.settings.popupCardBorderColor

                        ColumnLayout {
                            id: entryCol

                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: 10
                            spacing: 2

                            Text {
                                Layout.fillWidth: true
                                text: entryDelegate.modelData.title || ""
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                color: entryDelegate.isRead
                                    ? rssTicker.settings.readColor
                                    : rssTicker.settings.unreadColor
                                font: rssTicker.settings.popupFont
                            }

                            Text {
                                visible: (entryDelegate.modelData.published || "") !== ""
                                Layout.fillWidth: true
                                text: entryDelegate.modelData.published || ""
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: rssTicker.settings.popupSecondaryTextColor
                                font: rssTicker.settings.popupSmallFont
                            }
                        }

                        MouseArea {
                            id: entryArea

                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: rssTicker.openEntry(entryDelegate.modelData)
                        }
                    }
                }
            }
        }
    }
}
