pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: github

    component PopupIcons: QtObject {
        property string markRead
        property string refresh
        property string open
    }

    component Settings: QtObject {
        required property Theme theme

        // Placeholder: {count} is the number of unread notifications. Leave it empty to show only the logo.
        property string label: ""
        // A personal access token. If it is empty, you can sign in from the popup. To keep the token out of this file,
        // use Environment.value("NAME") to read it from an environment variable, for example from the .env file of
        // YASB.
        property string token: ""
        // How often to load the notifications, in milliseconds (60000 to 3600000)
        property int updateInterval: 300000
        // Maximum number of notifications, up to 100
        property int maxNotifications: 50
        property bool onlyUnread: false
        // Only show notifications with these reasons, for example ["mention", "review_requested"]. Leave it empty to
        // show all.
        property list<string> reasonFilters: []
        // Show the number of comments for issues and pull requests. This needs an additional request for each of them.
        property bool showCommentCount: true
        property bool hideEmpty: false
        property int popupWidth: 424
        property int popupHeight: 624
        // Icon on the bar, using iconFont and the text color. Leave it empty to show the GitHub logo.
        property string icon: ""
        property int iconSize: theme.bar.iconFont.pixelSize
        // Text on the bar. By default it uses the color of the theme and the font of the bar. Properties set in font
        // override the bar's font.
        property color textColor: theme.colors.text
        property font font
        // Icons use the icon font of the theme. Properties set here override it.
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
        // The dot on the bar for unread notifications and on every unread notification in the popup
        property color badgeColor: theme.colors.critical
        property color unreadColor: theme.colors.accent
        // Error messages in the popup
        property color errorColor: theme.colors.critical
        // The popup. Defaults to the colors of the theme.
        property color popupColor: theme.popup.background
        property color popupBorderColor: theme.popup.border
        property real popupRadius: theme.popup.radius
        property real popupGap: theme.popup.gap
        // Text in the popup. By default it uses the font family of the theme.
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
            markRead: "\ue73e"
            refresh: "\ue72c"
            open: "\ue76c"
        }
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
        // Size of the arrow in the link to GitHub
        property int footerIconSize: 10
        // Fonts for the titles of read and unread notifications
        property font notificationFont
        notificationFont.family: theme.popup.font.family
        notificationFont.pixelSize: 14
        property font unreadNotificationFont
        unreadNotificationFont.family: theme.popup.font.family
        unreadNotificationFont.pixelSize: 14
        unreadNotificationFont.weight: 600
        // Fonts for the text and the code when signing in
        property font signInFont
        signInFont.family: theme.popup.font.family
        signInFont.pixelSize: 15
        property font codeFont
        codeFont.family: "Consolas"
        codeFont.pixelSize: 24
        property int popupOpenDuration: theme.popup.openDuration
        property int popupCloseDuration: theme.popup.closeDuration
        property color popupTextColor: theme.colors.text
        property color popupSecondaryBackgroundColor: theme.colors.backgroundSecondary
        property color popupDividerColor: theme.colors.divider
        property color popupHoverColor: theme.colors.hover
        property color popupSelectedColor: theme.colors.selected
        property color popupSecondaryTextColor: theme.colors.textSecondary
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: github.theme
    }

    readonly property string edge: bar.edge
    property real now: Date.now()

    readonly property bool shown: !settings.hideEmpty || monitor.needsSignIn || monitor.unreadCount > 0 || monitor.error !== ""
    readonly property string text: format(settings.label)

    implicitWidth: shown ? content.implicitWidth : 0
    implicitHeight: shown ? content.implicitHeight : 0
    visible: shown
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: `GitHub, ${monitor.unreadCount} unread notifications`
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()

    function placePopup() {
        popup.place(github, edge, settings.popupGap, "center")
    }

    function format(template: string): string {
        return template.replace(/\{count\}/g, () => String(monitor.unreadCount))
    }

    function togglePopup() {
        if (popup.visible)
            popup.close()
        else {
            now = Date.now()
            placePopup()
            popup.open()
        }
    }

    function age(timestamp: string): string {
        const seconds = Math.max(0, (now - Date.parse(timestamp)) / 1000)
        if (!Number.isFinite(seconds)) return ""
        if (seconds < 60) return "now"
        if (seconds < 3600) return `${Math.floor(seconds / 60)}m`
        if (seconds < 86400) return `${Math.floor(seconds / 3600)}h`
        return `${Math.floor(seconds / 86400)}d`
    }

    Component.onDestruction: popup.hide()

    GitHubNotifications {
        id: monitor

        token: github.settings.token
        updateInterval: github.settings.updateInterval
        maxNotifications: github.settings.maxNotifications
        onlyUnread: github.settings.onlyUnread
        reasonFilters: github.settings.reasonFilters
        showCommentCount: github.settings.showCommentCount
    }

    Connections {
        target: github.Window.window
        function onVisibleChanged() {
            if (!github.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) github.placePopup() }
        function onYChanged() { if (popup.visible) github.placePopup() }
    }

    Timer {
        interval: 20000
        repeat: true
        running: popup.visible
        onTriggered: github.now = Date.now()
    }

    component SvgIcon: IconImage {
        sourceSize: Qt.size(width, height)
    }

    Row {
        id: content
        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Item {
            y: Math.round((parent.height - height) / 2)
            implicitWidth: github.settings.iconSize
            implicitHeight: github.settings.iconSize

            // The GitHub logo, shown if no icon is set. It is drawn thicker if the icon font is bold.
            SvgIcon {
                anchors.fill: parent
                visible: github.settings.icon === ""
                source: github.settings.icon === "" ? Qt.resolvedUrl(github.settings.iconFont.weight >= Font.DemiBold ? "icons/github-bold.svg"
                    : "icons/github.svg") : ""
                color: github.settings.textColor
                opacity: monitor.needsSignIn ? 0.55 : 1
            }

            Text {
                anchors.centerIn: parent
                visible: github.settings.icon !== ""
                text: github.settings.icon
                textFormat: Text.PlainText
                color: github.settings.textColor
                opacity: monitor.needsSignIn ? 0.55 : 1
                font.family: github.settings.iconFont.family
                font.weight: github.settings.iconFont.weight
                font.variableAxes: github.settings.iconFont.variableAxes
                font.pixelSize: github.settings.iconSize
            }

            Rectangle {
                x: parent.width - 5
                y: -1
                width: 6
                height: 6
                radius: 3
                visible: monitor.unreadCount > 0
                color: github.settings.badgeColor
            }
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && !github.bar.vertical
            text: github.text
            textFormat: Text.PlainText
            color: github.settings.textColor
            font: github.settings.font
        }
    }

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            if (mouse.button === Qt.LeftButton) github.togglePopup()
            else monitor.refresh()
        }
    }

    component FilterChip: Text {
        id: chip

        property bool checked: false

        signal clicked

        leftPadding: 10
        rightPadding: 10
        topPadding: 4
        bottomPadding: 4
        color: checked || chipArea.containsMouse ? github.settings.popupTextColor : github.settings.popupSecondaryTextColor
        opacity: enabled ? 1 : 0.4
        font: github.settings.popupSmallFont
        Accessible.role: Accessible.RadioButton
        Accessible.checked: checked
        Accessible.onPressAction: chip.clicked()

        Rectangle {
            anchors.fill: parent
            z: -1
            radius: height / 2
            color: chip.checked ? github.settings.popupSelectedColor : chipArea.containsMouse ? github.settings.popupHoverColor : "transparent"
        }

        MouseArea {
            id: chipArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: chip.clicked()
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
        Accessible.name: tip
        Accessible.onPressAction: button.clicked()
        ToolTip.visible: area.containsMouse && tip !== ""
        ToolTip.delay: 500
        ToolTip.text: tip

        Rectangle {
            anchors.fill: parent
            radius: 4
            color: area.containsMouse ? github.settings.popupHoverColor : button.checked ? github.settings.popupSelectedColor : "transparent"
        }

        Text {
            anchors.centerIn: parent
            text: button.glyph
            color: github.settings.popupTextColor
            opacity: button.checked || area.containsMouse ? 1 : 0.6
            font.family: github.settings.popupIconFont.family
            font.weight: github.settings.popupIconFont.weight
            font.variableAxes: github.settings.popupIconFont.variableAxes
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
        property real reveal: 0
        readonly property bool needsSignIn: monitor.needsSignIn || monitor.authBusy
        title: "GitHub notifications"
        width: github.settings.popupWidth
        height: Math.min(github.settings.popupHeight, github.Screen.height - 40)
        anchor: github
        font: github.settings.popupFont
        theme: github.theme
        backdropItem: surface
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: github.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: github.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: { if (!visible) reveal = 0 }

        Rectangle {
            id: surface
            anchors.fill: parent
            radius: github.settings.popupRadius
            color: github.settings.popupColor
            border.width: 1
            border.color: github.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: github.edge === "bottom" ? Item.Bottom : github.edge === "left" ? Item.Left
                : github.edge === "right" ? Item.Right : Item.Top

            RowLayout {
                id: toolbar
                x: 16; y: 12
                width: parent.width - 26
                height: 26
                spacing: 2

                Text {
                    Layout.rightMargin: 10
                    text: "GitHub"
                    color: github.settings.popupTextColor
                    font: github.settings.popupTitleFont
                }
                FilterChip {
                    text: "All"
                    checked: !monitor.onlyUnread
                    enabled: !popup.needsSignIn
                    onClicked: monitor.onlyUnread = false
                    Accessible.name: "All notifications"
                }
                FilterChip {
                    text: `Unread${monitor.unreadCount ? ` ${monitor.unreadCount}` : ""}`
                    checked: monitor.onlyUnread
                    enabled: !popup.needsSignIn
                    onClicked: monitor.onlyUnread = true
                    Accessible.name: `Unread notifications, ${monitor.unreadCount}`
                }
                Item { Layout.fillWidth: true }
                IconButton {
                    glyph: github.settings.popupIcons.markRead
                    tip: "Mark all as read"
                    enabled: monitor.unreadCount > 0 && !popup.needsSignIn
                    onClicked: monitor.markAllRead()
                }
                IconButton {
                    glyph: github.settings.popupIcons.refresh
                    tip: "Refresh"
                    enabled: !monitor.loading && !popup.needsSignIn
                    onClicked: monitor.refresh()
                }
            }
            // The line below the header
            Rectangle {
                id: headerLine
                y: toolbar.y + toolbar.height + 10
                width: parent.width
                height: 1
                color: github.settings.popupDividerColor
            }

            Rectangle {
                id: footerLink
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 1
                height: 40
                bottomLeftRadius: github.settings.popupRadius - 1
                bottomRightRadius: github.settings.popupRadius - 1
                color: footerArea.containsMouse ? Qt.tint(github.settings.popupSecondaryBackgroundColor, github.settings.popupHoverColor) : github.settings.popupSecondaryBackgroundColor
                Accessible.role: Accessible.Link
                Accessible.name: "Open notifications on GitHub"
                Accessible.onPressAction: {
                    Qt.openUrlExternally("https://github.com/notifications")
                    popup.close()
                }

                Rectangle {
                    width: parent.width
                    height: 1
                    color: github.settings.popupDividerColor
                }

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 15
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Open notifications on GitHub"
                    color: footerArea.containsMouse ? github.settings.popupTextColor : github.settings.popupSecondaryTextColor
                    font: github.settings.popupSmallFont
                }

                Text {
                    anchors.right: parent.right
                    anchors.rightMargin: 14
                    anchors.verticalCenter: parent.verticalCenter
                    text: github.settings.popupIcons.open
                    color: github.settings.popupTextColor
                    opacity: footerArea.containsMouse ? 1 : 0.75
                    font.family: github.settings.popupIconFont.family
                    font.weight: github.settings.popupIconFont.weight
                    font.variableAxes: github.settings.popupIconFont.variableAxes
                    font.pixelSize: github.settings.footerIconSize
                }

                MouseArea {
                    id: footerArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        Qt.openUrlExternally("https://github.com/notifications")
                        popup.close()
                    }
                }
            }

            Text {
                id: refreshError
                x: 18
                anchors.bottom: footerLink.top
                anchors.bottomMargin: 10
                width: parent.width - 36
                visible: monitor.error !== "" && !popup.needsSignIn && monitor.notifications.length > 0
                text: monitor.error
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                maximumLineCount: 3
                elide: Text.ElideRight
                color: github.settings.errorColor
                font: github.settings.popupSmallFont
            }

            ListView {
                id: list
                objectName: "notifications"
                x: 8; y: headerLine.y + headerLine.height + 8
                width: parent.width - 16
                height: (refreshError.visible ? refreshError.y : footerLink.y) - y - 8
                clip: true
                visible: !popup.needsSignIn
                model: monitor.notifications
                spacing: 2
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                delegate: Item {
                    id: row
                    required property var modelData
                    // Close the popup first. Opening an unread notification marks it as read, which updates the list
                    // and destroys this row.
                    function open() {
                        popup.close()
                        monitor.openNotification(modelData.id)
                    }
                    width: list.width
                    height: detailsText.y + detailsText.height + 10
                    Accessible.role: Accessible.Button
                    Accessible.name: `${modelData.statusLabel}: ${modelData.title}`
                    Accessible.onPressAction: open()
                    Rectangle {
                        anchors.fill: parent
                        radius: 6
                        color: github.settings.popupTextColor
                        opacity: rowMouse.containsMouse ? 0.07 : 0
                    }
                    Image {
                        x: 10; y: 11; width: 16; height: 16
                        sourceSize: Qt.size(16, 16)
                        source: Qt.resolvedUrl(`icons/${row.modelData.statusKey}.svg`)
                    }
                    Text {
                        id: subjectTitle
                        x: 38; y: 9; width: parent.width - 56
                        text: row.modelData.title
                        textFormat: Text.PlainText
                        color: github.settings.popupTextColor
                        font: row.modelData.unread ? github.settings.unreadNotificationFont : github.settings.notificationFont
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                    Text {
                        id: detailsText
                        x: 38; y: subjectTitle.y + subjectTitle.height + 3
                        width: timestampLabel.x - x - 8
                        text: row.modelData.details ?? ""
                        textFormat: Text.PlainText
                        color: github.settings.popupSecondaryTextColor
                        font: github.settings.popupSmallFont
                        elide: Text.ElideRight
                    }
                    Text {
                        id: timestampLabel
                        anchors.right: parent.right; anchors.rightMargin: 12
                        y: detailsText.y
                        text: github.age(row.modelData.updated_at)
                        color: github.settings.popupSecondaryTextColor
                        font: github.settings.popupSmallFont
                    }
                    Rectangle {
                        x: parent.width - 11; y: 16
                        width: 5; height: 5; radius: 3
                        visible: row.modelData.unread
                        color: github.settings.unreadColor
                    }
                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: row.open()
                    }
                }
            }

            Column {
                anchors.centerIn: parent
                width: parent.width - 48
                spacing: 12
                visible: popup.needsSignIn
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: monitor.authCode ? monitor.authCode : monitor.authBusy ? "Connecting to GitHub..." : "Sign in to GitHub"
                    color: github.settings.popupTextColor
                    font: monitor.authCode ? github.settings.codeFont : github.settings.signInFont
                }
                Text {
                    width: parent.width
                    text: monitor.authCode ? "Enter this code on GitHub to authorize YASB."
                        : monitor.error || "Connect your account to see notifications."
                    textFormat: Text.PlainText
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    color: github.settings.popupSecondaryTextColor
                    font: github.settings.popupSmallFont
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 8
                    Button { text: "Sign in"; visible: !monitor.authBusy; onClicked: monitor.signIn() }
                    Button { text: "Copy code"; visible: monitor.authCode !== ""; onClicked: monitor.copyCode() }
                    Button { text: "Open GitHub"; visible: monitor.authCode !== ""; onClicked: monitor.openSignInPage() }
                    Button { text: "Cancel"; flat: true; visible: monitor.authBusy; onClicked: monitor.cancelSignIn() }
                }
            }

            Column {
                anchors.centerIn: parent
                width: parent.width - 48
                spacing: 12
                visible: !popup.needsSignIn && monitor.notifications.length === 0
                BusyIndicator {
                    anchors.horizontalCenter: parent.horizontalCenter
                    running: monitor.loading && visible
                    visible: monitor.loading
                    width: 28; height: 28
                }
                Text {
                    width: parent.width
                    text: monitor.loading ? "Fetching notifications..."
                        : monitor.error ? "Notifications could not be fetched."
                        : monitor.onlyUnread ? "No unread notifications" : "No notifications"
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    color: github.settings.popupSecondaryTextColor
                    font: github.settings.popupFont
                }
                Text {
                    width: parent.width
                    visible: monitor.error !== "" && !monitor.loading
                    text: monitor.error
                    textFormat: Text.PlainText
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    color: github.settings.errorColor
                    font: github.settings.popupSmallFont
                }
            }
        }
    }
}
