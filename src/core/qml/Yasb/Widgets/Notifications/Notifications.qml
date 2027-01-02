pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: notifications

    component PopupIcons: QtObject {
        property string doNotDisturb
        property string clearAll
        property string dismiss
        property string empty
        property string open
        property string expand
        property string collapse
    }

    component Settings: QtObject {
        required property Theme theme

        property bool hideEmpty: false
        property bool showFullText: false
        property int popupWidth: 364
        // The popup grows with its notifications up to this height
        property int popupHeight: 544
        // The bell on the bar, drawn in iconFont and the text colour, and the one while Do Not Disturb is on
        property string icon: "\uea8f"
        property string doNotDisturbIcon: "\ue7ed"
        property int iconSize: theme.bar.iconFont.pixelSize
        // Text on the bar takes the theme's colour, and labels the bar's font; parts set in font replace the bar's
        property color textColor: theme.colors.text
        // Glyphs take the theme's icon font, each part unless the widget file sets it
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
        // The dot on the bar while there are notifications
        property color badgeColor: theme.colors.critical
        // The popup: the theme's, unless set here
        property color popupColor: theme.popup.background
        property color popupBorderColor: theme.popup.border
        property real popupRadius: theme.popup.radius
        property real popupGap: theme.popup.gap
        // Text in the popup: the theme's font family, in this widget's sizes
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
        readonly property PopupIcons popupIcons: PopupIcons {
            doNotDisturb: "\ue7ed"
            clearAll: "\ue74d"
            // The X on each app's group and on each notification
            dismiss: "\ue711"
            empty: "\uea8f"
            open: "\ue76c"
            expand: "\ue70d"
            collapse: "\ue70e"
        }
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
        // The glyph when there are no notifications, and the arrow of the settings link
        property int emptyIconSize: 28
        property int footerIconSize: 10
        // Each app's name over its notifications; each notification's title, age and attribution
        property font appNameFont
        appNameFont.family: theme.popup.font.family
        appNameFont.pixelSize: 12
        appNameFont.weight: 600
        property font notificationTitleFont
        notificationTitleFont.family: theme.popup.font.family
        notificationTitleFont.pixelSize: 13
        notificationTitleFont.weight: 600
        property font timeFont
        timeFont.family: theme.popup.font.family
        timeFont.pixelSize: 11
        property font attributionFont
        attributionFont.family: theme.popup.font.family
        attributionFont.pixelSize: 11
        property int popupOpenDuration: theme.popup.openDuration
        property int popupCloseDuration: theme.popup.closeDuration
        property color popupSecondaryTextColor: theme.colors.textSecondary
        property color popupTextColor: theme.colors.text
        property color popupSecondaryBackgroundColor: theme.colors.backgroundSecondary
        property color popupDividerColor: theme.colors.divider
        property color popupHoverColor: theme.colors.hover
        property color popupSelectedColor: theme.colors.selected
        property color popupCardColor: theme.colors.card
        property color popupCardBorderColor: theme.colors.cardBorder
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: notifications.theme
    }

    readonly property bool dark: theme.dark
    readonly property string edge: bar.edge
    property real now: Date.now()
    readonly property var groups: {
        const groups = []
        const byApp = new Map()
        for (const item of center.notifications) {
            const key = `${item.appId}|${item.appName}`
            let group = byApp.get(key)
            if (!group) {
                group = { appId: item.appId, appName: item.appName, icon: item.icon, items: [] }
                byApp.set(key, group)
                groups.push(group)
            }
            group.items.push(item)
        }
        return groups
    }

    function age(time: real): string {
        const seconds = Math.max(0, (now - time) / 1000)
        if (seconds < 60) return "now"
        if (seconds < 3600) return `${Math.floor(seconds / 60)}m`
        if (seconds < 86400) return `${Math.floor(seconds / 3600)}h`
        return `${Math.floor(seconds / 86400)}d`
    }

    function placePopup() {
        popup.place(notifications, edge, settings.popupGap, "center")
    }

    function togglePopup() {
        if (popup.visible)
            popup.close()
        else {
            now = Date.now()
            center.refresh()
            placePopup()
            popup.open()
        }
    }

    readonly property bool shown: !settings.hideEmpty || center.notifications.length > 0

    implicitWidth: shown ? label.implicitWidth : 0
    implicitHeight: shown ? label.implicitHeight : 0
    visible: shown
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: `Notifications, ${center.notifications.length}`
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()

    Component.onDestruction: popup.hide()

    NotificationCenter { id: center }

    Connections {
        target: notifications.Window.window
        function onVisibleChanged() {
            if (!notifications.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) notifications.placePopup() }
        function onYChanged() { if (popup.visible) notifications.placePopup() }
    }

    // Keep the popup anchored when its height changes
    Connections {
        target: popup
        function onHeightChanged() { if (popup.visible) notifications.placePopup() }
    }

    Timer {
        interval: 30000
        repeat: true
        running: popup.visible
        onTriggered: notifications.now = Date.now()
    }

    Item {
        id: label
        x: Math.max(0, Math.round((parent.width - width) / 2))
        y: Math.round((parent.height - height) / 2)
        implicitWidth: notifications.settings.iconSize
        implicitHeight: notifications.settings.iconSize

        Text {
            anchors.centerIn: parent
            text: center.doNotDisturb ? notifications.settings.doNotDisturbIcon : notifications.settings.icon
            color: notifications.settings.textColor
            font.family: notifications.settings.iconFont.family
            font.weight: notifications.settings.iconFont.weight
            font.variableAxes: notifications.settings.iconFont.variableAxes
            font.pixelSize: notifications.settings.iconSize
        }

        Rectangle {
            objectName: "dot"
            x: parent.width - 6
            y: -1
            width: 6
            height: 6
            radius: 3
            visible: center.notifications.length > 0
            color: notifications.settings.badgeColor
        }
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            if (mouse.button === Qt.LeftButton)
                notifications.togglePopup()
            else
                center.openNotificationCenter()
        }
    }

    component IconButton: Item {
        id: button

        property string glyph
        property int iconSize: 14
        property bool checked: false
        property string tip

        signal clicked

        implicitWidth: iconSize + 12
        implicitHeight: iconSize + 12
        opacity: enabled ? 1 : 0.4
        Accessible.role: Accessible.Button
        Accessible.onPressAction: button.clicked()
        ToolTip.visible: area.containsMouse && tip !== ""
        ToolTip.delay: 500
        ToolTip.text: tip

        Rectangle {
            anchors.fill: parent
            radius: 4
            color: area.containsMouse ? notifications.settings.popupHoverColor : button.checked ? notifications.settings.popupSelectedColor : "transparent"
        }

        Text {
            anchors.centerIn: parent
            text: button.glyph
            color: notifications.settings.popupTextColor
            opacity: button.checked || area.containsMouse ? 1 : 0.6
            font.family: notifications.settings.popupIconFont.family
            font.weight: notifications.settings.popupIconFont.weight
            font.variableAxes: notifications.settings.popupIconFont.variableAxes
            font.pixelSize: button.iconSize
        }

        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true
            onClicked: button.clicked()
        }
    }

    BackdropPopup {
        id: popup
        objectName: "popup"
        property real reveal: 0
        readonly property real listHeight: notifications.groups.length > 0
            ? Math.min(column.implicitHeight, notifications.settings.popupHeight - header.implicitHeight - footer.implicitHeight - 28) : 120
        title: "Notifications"
        width: notifications.settings.popupWidth
        height: popupContent.implicitHeight
        anchor: notifications
        font: notifications.settings.popupFont
        theme: notifications.theme
        backdropItem: surface
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: notifications.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: notifications.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: { if (!visible) reveal = 0 }

        Rectangle {
            id: surface
            anchors.fill: parent
            radius: notifications.settings.popupRadius
            color: notifications.settings.popupColor
            border.width: 1
            border.color: notifications.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: notifications.edge === "bottom" ? Item.Bottom : notifications.edge === "left" ? Item.Left
                : notifications.edge === "right" ? Item.Right : Item.Top

            Rectangle {
                id: logoMask
                width: 36
                height: 36
                radius: 18
                visible: false
                layer.enabled: popup.visible
                layer.textureSize: Qt.size(72, 72)
            }

            ColumnLayout {
                id: popupContent
                width: parent.width
                spacing: 0

                RowLayout {
                    id: header
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 10
                    Layout.topMargin: 12
                    Layout.bottomMargin: 10
                    spacing: 2

                    Text {
                        Layout.fillWidth: true
                        text: "Notifications"
                        color: notifications.settings.popupTextColor
                        font: notifications.settings.popupTitleFont
                    }
                    IconButton {
                        visible: center.doNotDisturbAvailable
                        glyph: notifications.settings.popupIcons.doNotDisturb
                        checked: center.doNotDisturb
                        tip: center.doNotDisturb ? "Do not disturb is on" : "Do not disturb"
                        onClicked: center.setDoNotDisturb(!center.doNotDisturb)
                        Accessible.name: center.doNotDisturb ? "Turn off do not disturb" : "Turn on do not disturb"
                    }
                    IconButton {
                        glyph: notifications.settings.popupIcons.clearAll
                        enabled: center.notifications.length > 0
                        tip: "Clear all"
                        onClicked: center.clearAll()
                        Accessible.name: "Clear all"
                    }
                }
                // The header's bottom line
                Rectangle {
                    Layout.fillWidth: true
                    Layout.bottomMargin: 8
                    implicitHeight: 1
                    color: notifications.settings.popupDividerColor
                }

                Item {
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    Layout.rightMargin: 8
                    Layout.preferredHeight: popup.listHeight

                    Column {
                        anchors.centerIn: parent
                        width: parent.width - 32
                        spacing: 10
                        visible: notifications.groups.length === 0
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: notifications.settings.popupIcons.empty
                            color: notifications.settings.popupSecondaryTextColor
                            font.family: notifications.settings.popupIconFont.family
                            font.weight: notifications.settings.popupIconFont.weight
                            font.variableAxes: notifications.settings.popupIconFont.variableAxes
                            font.pixelSize: notifications.settings.emptyIconSize
                        }
                        Text {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                            text: center.allowed ? "No new notifications"
                                : "Notification access is turned off in Windows privacy settings"
                            color: notifications.settings.popupSecondaryTextColor
                            font: notifications.settings.popupFont
                        }
                    }

                    Flickable {
                        id: list
                        anchors.fill: parent
                        visible: notifications.groups.length > 0
                        contentHeight: column.implicitHeight
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {}

                        Column {
                            id: column
                            width: list.width
                            spacing: 14

                            Repeater {
                                model: notifications.groups
                                delegate: Column {
                                    id: group
                                    required property var modelData
                                    width: column.width
                                    spacing: 6

                                    RowLayout {
                                        width: parent.width
                                        spacing: 8
                                        Image {
                                            Layout.leftMargin: 4
                                            Layout.preferredWidth: 16
                                            Layout.preferredHeight: 16
                                            visible: group.modelData.icon !== ""
                                            source: group.modelData.icon
                                            sourceSize: Qt.size(16, 16)
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: group.modelData.appName
                                            textFormat: Text.PlainText
                                            color: notifications.settings.popupSecondaryTextColor
                                            font: notifications.settings.appNameFont
                                            elide: Text.ElideRight
                                        }
                                        IconButton {
                                            visible: group.modelData.appId !== ""
                                            glyph: notifications.settings.popupIcons.dismiss
                                            iconSize: 10
                                            tip: `Clear ${group.modelData.appName}`
                                            onClicked: center.clearApp(group.modelData.appId)
                                            Accessible.name: `Clear ${group.modelData.appName}`
                                        }
                                    }

                                    Repeater {
                                        model: group.modelData.items
                                        delegate: Rectangle {
                                            id: card
                                            required property var modelData
                                            property bool expanded: false
                                            width: group.width
                                            height: body.implicitHeight + 20
                                            radius: 8
                                            color: hover.hovered ? Qt.tint(notifications.settings.popupCardColor, notifications.settings.popupHoverColor) : notifications.settings.popupCardColor
                                            border.width: 1
                                            border.color: notifications.settings.popupCardBorderColor
                                            Accessible.role: Accessible.Button
                                            Accessible.name: `${modelData.title}. ${modelData.body}`
                                            Accessible.onPressAction: {
                                                center.activate(modelData.id)
                                                popup.close()
                                            }

                                            HoverHandler {
                                                id: hover
                                            }
                                            MouseArea {
                                                anchors.fill: parent
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: {
                                                    center.activate(card.modelData.id)
                                                    popup.close()
                                                }
                                            }

                                            ColumnLayout {
                                                id: body
                                                x: 10
                                                y: 10
                                                width: parent.width - 20
                                                spacing: 8

                                                Image {
                                                    Layout.fillWidth: true
                                                    Layout.preferredHeight: Math.round(width / 2)
                                                    visible: card.modelData.hero !== ""
                                                    source: card.modelData.hero
                                                    sourceSize.width: visible && width > 0 ? Math.round(width) : 0
                                                    fillMode: Image.PreserveAspectCrop
                                                    asynchronous: true
                                                    clip: true
                                                }

                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 10

                                                    Item {
                                                        Layout.preferredWidth: 36
                                                        Layout.preferredHeight: 36
                                                        Layout.alignment: Qt.AlignTop
                                                        visible: card.modelData.logo !== ""
                                                        Image {
                                                            id: logo
                                                            anchors.fill: parent
                                                            visible: !card.modelData.logoCircle
                                                            source: card.modelData.logo
                                                            sourceSize: Qt.size(72, 72)
                                                            fillMode: Image.PreserveAspectCrop
                                                            asynchronous: true
                                                        }
                                                        MultiEffect {
                                                            anchors.fill: parent
                                                            visible: card.modelData.logoCircle
                                                            source: logo
                                                            maskEnabled: true
                                                            maskSource: logoMask
                                                        }
                                                    }

                                                    ColumnLayout {
                                                        Layout.fillWidth: true
                                                        spacing: 2
                                                        RowLayout {
                                                            Layout.fillWidth: true
                                                            spacing: 6
                                                            Text {
                                                                Layout.fillWidth: true
                                                                text: card.modelData.title
                                                                textFormat: Text.PlainText
                                                                color: notifications.settings.popupTextColor
                                                                font: notifications.settings.notificationTitleFont
                                                                elide: Text.ElideRight
                                                            }
                                                            Item {
                                                                Layout.preferredWidth: 24
                                                                Layout.preferredHeight: 20
                                                                Text {
                                                                    anchors.right: parent.right
                                                                    anchors.verticalCenter: parent.verticalCenter
                                                                    visible: !hover.hovered
                                                                    text: notifications.age(card.modelData.time)
                                                                    color: notifications.settings.popupSecondaryTextColor
                                                                    font: notifications.settings.timeFont
                                                                }
                                                                IconButton {
                                                                    anchors.centerIn: parent
                                                                    implicitWidth: 22
                                                                    implicitHeight: 22
                                                                    visible: hover.hovered
                                                                    glyph: notifications.settings.popupIcons.dismiss
                                                                    iconSize: 10
                                                                    onClicked: center.dismiss(card.modelData.id)
                                                                    Accessible.name: "Dismiss"
                                                                }
                                                            }
                                                        }
                                                        Text {
                                                            id: bodyText
                                                            objectName: "notificationBody"
                                                            Layout.fillWidth: true
                                                            visible: text !== ""
                                                            text: card.modelData.body
                                                            textFormat: Text.PlainText
                                                            color: notifications.settings.popupSecondaryTextColor
                                                            font: notifications.settings.popupSmallFont
                                                            wrapMode: Text.Wrap
                                                            maximumLineCount: (notifications.settings.showFullText || card.expanded) ? 2147483647 : 4
                                                            elide: (notifications.settings.showFullText || card.expanded) ? Text.ElideNone : Text.ElideRight
                                                        }
                                                        IconButton {
                                                            objectName: "expandBodyButton"
                                                            Layout.alignment: Qt.AlignRight
                                                            implicitWidth: 22
                                                            implicitHeight: 18
                                                            visible: !notifications.settings.showFullText && bodyText.text !== "" && (bodyText.truncated || card.expanded)
                                                            glyph: card.expanded ? notifications.settings.popupIcons.collapse : notifications.settings.popupIcons.expand
                                                            iconSize: 10
                                                            tip: card.expanded ? "Show less" : "Show more"
                                                            onClicked: card.expanded = !card.expanded
                                                            Accessible.name: card.expanded ? "Collapse notification text" : "Expand notification text"
                                                        }
                                                        Text {
                                                            Layout.fillWidth: true
                                                            visible: text !== ""
                                                            text: card.modelData.attribution
                                                            textFormat: Text.PlainText
                                                            color: notifications.settings.popupSecondaryTextColor
                                                            font: notifications.settings.attributionFont
                                                            elide: Text.ElideRight
                                                        }
                                                    }
                                                }

                                                Image {
                                                    Layout.fillWidth: true
                                                    Layout.preferredHeight: Math.min(160, implicitHeight * width / Math.max(1, implicitWidth))
                                                    visible: card.modelData.image !== ""
                                                    source: card.modelData.image
                                                    sourceSize.width: visible && width > 0 ? Math.round(width) : 0
                                                    fillMode: Image.PreserveAspectFit
                                                    horizontalAlignment: Image.AlignLeft
                                                    asynchronous: true
                                                }

                                                Flow {
                                                    Layout.fillWidth: true
                                                    spacing: 6
                                                    visible: (card.modelData.actions ?? []).length > 0

                                                    Repeater {
                                                        model: card.modelData.actions ?? []
                                                        delegate: Button {
                                                            id: actionBtn
                                                            required property var modelData
                                                            text: actionBtn.modelData.label
                                                            leftPadding: 10
                                                            rightPadding: 10
                                                            topPadding: 4
                                                            bottomPadding: 4
                                                            hoverEnabled: true
                                                            Accessible.name: actionBtn.modelData.label
                                                            contentItem: Text {
                                                                text: actionBtn.text
                                                                textFormat: Text.PlainText
                                                                font: notifications.settings.popupSmallFont
                                                                color: notifications.settings.popupTextColor
                                                                horizontalAlignment: Text.AlignHCenter
                                                                verticalAlignment: Text.AlignVCenter
                                                                elide: Text.ElideRight
                                                            }
                                                            background: Rectangle {
                                                                implicitHeight: 26
                                                                radius: 6
                                                                color: actionBtn.hovered || actionBtn.pressed
                                                                    ? Qt.tint(notifications.settings.popupSecondaryBackgroundColor, notifications.settings.popupHoverColor)
                                                                    : notifications.settings.popupSecondaryBackgroundColor
                                                                border.width: 1
                                                                border.color: notifications.settings.popupCardBorderColor
                                                            }
                                                            onClicked: {
                                                                center.invokeAction(card.modelData.id, actionBtn.modelData.id)
                                                                popup.close()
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
                    }
                }

                Rectangle {
                    id: footer
                    Layout.fillWidth: true
                    Layout.topMargin: 8
                    Layout.leftMargin: 1
                    Layout.rightMargin: 1
                    Layout.bottomMargin: 1
                    implicitHeight: 40
                    bottomLeftRadius: notifications.settings.popupRadius - 1
                    bottomRightRadius: notifications.settings.popupRadius - 1
                    color: footerArea.containsMouse ? Qt.tint(notifications.settings.popupSecondaryBackgroundColor, notifications.settings.popupHoverColor) : notifications.settings.popupSecondaryBackgroundColor
                    Accessible.role: Accessible.Button
                    Accessible.name: "Open Notification Center"
                    Accessible.onPressAction: {
                        center.openNotificationCenter()
                        popup.close()
                    }

                    Rectangle {
                        width: parent.width
                        height: 1
                        color: notifications.settings.popupDividerColor
                    }

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 15
                        anchors.verticalCenter: parent.verticalCenter
                        text: "Open Notification Center"
                        color: footerArea.containsMouse ? notifications.settings.popupTextColor : notifications.settings.popupSecondaryTextColor
                        font: notifications.settings.popupSmallFont
                    }

                    Text {
                        anchors.right: parent.right
                        anchors.rightMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        text: notifications.settings.popupIcons.open
                        color: notifications.settings.popupTextColor
                        opacity: footerArea.containsMouse ? 1 : 0.75
                        font.family: notifications.settings.popupIconFont.family
                        font.weight: notifications.settings.popupIconFont.weight
                        font.variableAxes: notifications.settings.popupIconFont.variableAxes
                        font.pixelSize: notifications.settings.footerIconSize
                    }

                    MouseArea {
                        id: footerArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            center.openNotificationCenter()
                            popup.close()
                        }
                    }
                }
            }
        }
    }
}
