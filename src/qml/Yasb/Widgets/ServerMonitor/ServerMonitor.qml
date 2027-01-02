pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: serverMonitor

    component Settings: QtObject {
        required property Theme theme

        // A list of URLs or objects such as { name: "Router", url: "http://192.168.1.1" }. Servers added in the popup
        // are shown after these.
        property var servers: []
        // How often to check the servers, and the timeout for each network operation, in seconds
        property int updateInterval: 300
        property int timeout: 5
        property bool sslCheck: true
        property bool sslVerify: true
        // Show a warning if a certificate expires in fewer days than this
        property int sslWarning: 30
        property bool notifyOffline: false
        property bool notifySsl: false
        property string label: ""
        property string alternateLabel: "{online}/{offline} of {total}"
        property string icon: "\uf760"
        property int iconSize: theme.bar.iconFont.pixelSize
        property bool tooltip: true
        property string hotkey: ""
        property string alternateHotkey: ""
        property int popupWidth: 404
        // Alignment of the popup with the widget: left, center or right. On a vertical bar: top, center or bottom.
        property string popupAlignment: "center"
        property int maxListHeight: 360
        property color onlineColor: theme.colors.success
        property color offlineColor: theme.colors.critical
        property color warningColor: theme.colors.warning
        // Text on the bar. By default it uses the color of the theme and the font of the bar. Properties set in font
        // override the bar's font.
        property color textColor: theme.colors.text
        property font font
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
        // The popup. Defaults to the colors of the theme.
        property color popupColor: theme.popup.background
        property color popupBorderColor: theme.popup.border
        property color popupTextColor: theme.colors.text
        property color popupSecondaryTextColor: theme.colors.textSecondary
        property real popupRadius: theme.popup.radius
        property real popupGap: theme.popup.gap
        // Text in the popup. By default it uses the font family of the theme.
        property font popupFont
        popupFont.family: theme.popup.font.family
        popupFont.pixelSize: 13
        property font popupSmallFont
        popupSmallFont.family: theme.popup.font.family
        popupSmallFont.pixelSize: 12
        property int popupOpenDuration: theme.popup.openDuration
        property int popupCloseDuration: theme.popup.closeDuration
        property color popupSecondaryBackgroundColor: theme.colors.backgroundSecondary
        property color popupDividerColor: theme.colors.divider
        property color popupTertiaryTextColor: theme.colors.textTertiary
        property color popupHoverColor: theme.colors.hover
        property font popupTitleFont
        popupTitleFont.family: theme.popup.font.family
        popupTitleFont.pixelSize: 16
        popupTitleFont.weight: 600
        // Font of the server names
        property font popupStrongFont
        popupStrongFont.family: theme.popup.font.family
        popupStrongFont.pixelSize: 13
        popupStrongFont.weight: 600
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
        property int popupIconSize: 14
        property string editIcon: "\ue70f"
        property string removeIcon: "\ue74d"
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: serverMonitor.theme
    }

    property bool showAlternate: false

    readonly property bool dark: theme.dark
    readonly property string edge: bar.edge

    readonly property var results: monitor.results
    readonly property int offlineCount: results.filter(server => server.status === "Offline").length
    readonly property int onlineCount: results.length - offlineCount
    readonly property bool hasWarning: results.some(server => warning(server))
    readonly property string summary: results.length > 0
        ? qsTr("%1 online · %2 offline").arg(onlineCount).arg(offlineCount) : ""
    readonly property string checked: {
        const at = monitor.updated
        if (!(at instanceof Date) || isNaN(at))
            return ""
        const time = Qt.formatTime(at, Qt.locale().timeFormat(Locale.ShortFormat))
        return at.toDateString() === new Date().toDateString() ? time
            : `${Qt.locale().dayName(at.getDay(), Locale.ShortFormat)} ${time}`
    }
    readonly property string placeholder: monitor.error || (monitor.loading ? qsTr("Checking servers...")
        : monitor.configured ? qsTr("Waiting for the first check...") : qsTr("No servers configured"))
    readonly property var checkSettings: [settings.servers ?? [], settings.sslVerify, settings.sslCheck, settings.timeout, settings.updateInterval,
        settings.sslWarning, settings.notifyOffline, settings.notifySsl]

    function configureMonitor() {
        monitor.configure(...checkSettings)
    }

    onCheckSettingsChanged: Qt.callLater(serverMonitor.configureMonitor)
    Component.onCompleted: Qt.callLater(serverMonitor.configureMonitor)
    Component.onDestruction: popup.hide()

    function warning(server: var): bool {
        return typeof server.ssl === "number" && server.ssl < settings.sslWarning
    }

    function labelText(template: string): string {
        return template.replace(/\{online\}/g, String(onlineCount))
            .replace(/\{offline\}/g, String(offlineCount)).replace(/\{total\}/g, String(results.length))
    }

    function details(server: var): string {
        if (typeof server.response_code !== "number")
            return qsTr("Server is unreachable")
        const parts = [qsTr("%1 ms").arg(server.response_time), qsTr("HTTP %1").arg(server.response_code)]
        if (typeof server.ssl === "number") {
            parts.push(server.ssl < 0 ? qsTr("Certificate expired")
                : qsTr("Certificate expires in %n day(s)", "", server.ssl))
        }
        return parts.join(" · ")
    }

    function placePopup() {
        popup.place(serverMonitor, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible)
            popup.close()
        else {
            placePopup()
            popup.open()
        }
    }

    function refresh() { monitor.refresh() }

    // An empty URL adds a new server
    function openForm(url: string, name: string) {
        popup.editedUrl = url
        popup.editedName = name
        urlField.text = url
        nameField.text = name === url ? "" : name
        popup.editing = true
        urlField.forceActiveFocus()
    }

    function saveServer() {
        if (urlField.text.trim() === "")
            return
        monitor.saveServer(popup.editedUrl, popup.editedName, urlField.text, nameField.text)
        popup.editing = false
    }

    implicitWidth: barRow.implicitWidth
    implicitHeight: barRow.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: summary ? qsTr("Server Monitor, %1").arg(summary) : qsTr("Server Monitor")
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()

    ServerChecks {
        id: monitor
        objectName: "monitor"
    }

    Hotkey { keys: serverMonitor.settings.hotkey; onActivated: serverMonitor.togglePopup() }
    Hotkey { keys: serverMonitor.settings.alternateHotkey; onActivated: serverMonitor.showAlternate = !serverMonitor.showAlternate }

    Connections {
        target: serverMonitor.Window.window
        function onVisibleChanged() { if (!serverMonitor.Window.window?.visible) popup.hide() }
        function onXChanged() { if (popup.visible) serverMonitor.placePopup() }
        function onYChanged() { if (popup.visible) serverMonitor.placePopup() }
    }

    component StatusMark: Rectangle {
        property bool ring: false
        property color ink: serverMonitor.settings.textColor
        implicitWidth: 12
        implicitHeight: 12
        radius: width / 2
        color: ring ? "transparent" : ink
        border.color: ink
        border.width: ring ? 2 : 0
    }

    Row {
        id: barRow
        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            visible: serverMonitor.settings.icon !== ""
            text: serverMonitor.settings.icon
            textFormat: Text.PlainText
            color: serverMonitor.offlineCount > 0 ? serverMonitor.settings.offlineColor : serverMonitor.hasWarning ? serverMonitor.settings.warningColor
                : serverMonitor.results.length ? serverMonitor.settings.onlineColor : serverMonitor.settings.textColor
            font.family: serverMonitor.settings.iconFont.family
            font.weight: serverMonitor.settings.iconFont.weight
            font.variableAxes: serverMonitor.settings.iconFont.variableAxes
            font.pixelSize: serverMonitor.settings.iconSize
        }
        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            text: serverMonitor.labelText(serverMonitor.showAlternate ? serverMonitor.settings.alternateLabel : serverMonitor.settings.label)
            visible: text !== "" && (!serverMonitor.bar.vertical || serverMonitor.settings.icon === "")
            textFormat: Text.PlainText
            color: serverMonitor.settings.textColor
            font: serverMonitor.settings.font
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        onClicked: event => {
            if (event.button === Qt.LeftButton)
                serverMonitor.togglePopup()
            else
                serverMonitor.showAlternate = !serverMonitor.showAlternate
        }
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: serverMonitor.settings.tooltip && mouse.containsMouse && !popup.visible
        delay: 400
        text: serverMonitor.summary || serverMonitor.placeholder
        x: serverMonitor.edge === "left" ? serverMonitor.width + 6 : serverMonitor.edge === "right" ? -implicitWidth - 6 : (serverMonitor.width - implicitWidth) / 2
        y: serverMonitor.bar.vertical ? (serverMonitor.height - implicitHeight) / 2 : serverMonitor.edge === "bottom" ? -implicitHeight - 6 : serverMonitor.height + 6
    }

    BackdropPopup {
        id: popup

        property real reveal: 0
        property bool editing: false
        property string editedUrl: ""
        property string editedName: ""

        objectName: "menu"
        title: qsTr("Server Monitor")
        anchor: serverMonitor
        font: serverMonitor.settings.popupFont
        theme: serverMonitor.theme
        backdropItem: panel
        width: Math.min(Math.max(244, serverMonitor.settings.popupWidth), serverMonitor.Screen.width - 32)
        height: Math.min(popupContent.implicitHeight, serverMonitor.Screen.desktopAvailableHeight - 40)
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: serverMonitor.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: serverMonitor.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible) {
                reveal = 0
                editing = false
            }
        }
        onHeightChanged: { if (visible) serverMonitor.placePopup() }
        onWidthChanged: { if (visible) serverMonitor.placePopup() }

        Rectangle {
            id: panel
            anchors.fill: parent
            radius: serverMonitor.settings.popupRadius
            color: serverMonitor.settings.popupColor
            border.width: 1
            border.color: serverMonitor.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: serverMonitor.edge === "bottom" ? Item.Bottom : serverMonitor.edge === "left" ? Item.Left
                : serverMonitor.edge === "right" ? Item.Right : Item.Top
            clip: true

            component PopupText: Text {
                color: serverMonitor.settings.popupTextColor
                font: serverMonitor.settings.popupFont
                textFormat: Text.PlainText
            }

            component IconButton: AbstractButton {
                id: iconButton

                implicitWidth: 28
                implicitHeight: 28
                hoverEnabled: true
                contentItem: PopupText {
                    text: iconButton.text
                    color: serverMonitor.settings.popupSecondaryTextColor
                    font.family: serverMonitor.settings.popupIconFont.family
                    font.weight: serverMonitor.settings.popupIconFont.weight
                    font.variableAxes: serverMonitor.settings.popupIconFont.variableAxes
                    font.pixelSize: serverMonitor.settings.popupIconSize
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: 4
                    color: iconButton.hovered || iconButton.visualFocus ? serverMonitor.settings.popupHoverColor : "transparent"
                }
            }

            component FooterButton: Button {
                id: footerButton

                hoverEnabled: true
                leftPadding: 8
                rightPadding: 8
                HoverHandler {
                    enabled: footerButton.enabled
                    cursorShape: Qt.PointingHandCursor
                }
                contentItem: PopupText {
                    text: footerButton.text
                    color: !footerButton.enabled ? serverMonitor.settings.popupTertiaryTextColor
                        : footerButton.hovered || footerButton.visualFocus ? serverMonitor.settings.popupTextColor : serverMonitor.settings.popupSecondaryTextColor
                    font: serverMonitor.settings.popupSmallFont
                }
                background: Rectangle {
                    radius: 4
                    color: footerButton.hovered || footerButton.visualFocus
                        ? serverMonitor.settings.popupHoverColor : "transparent"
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
                    Layout.bottomMargin: 10
                    spacing: 8

                    PopupText {
                        Layout.fillWidth: true
                        text: !popup.editing ? qsTr("Server Monitor")
                            : popup.editedUrl === "" ? qsTr("Add server") : qsTr("Edit server")
                        font: serverMonitor.settings.popupTitleFont
                    }
                    PopupText {
                        objectName: "summary"
                        visible: !popup.editing
                        text: serverMonitor.summary
                        font: serverMonitor.settings.popupSmallFont
                        color: serverMonitor.settings.popupTertiaryTextColor
                    }
                }

                LoadingLine {
                    Layout.fillWidth: true
                    running: monitor.loading
                    trackColor: serverMonitor.settings.popupDividerColor
                }

                PopupText {
                    Layout.fillWidth: true
                    Layout.margins: 16
                    visible: !popup.editing && (!serverMonitor.results.length || !!monitor.error)
                    text: serverMonitor.placeholder
                    wrapMode: Text.Wrap
                    font: serverMonitor.settings.popupSmallFont
                    color: monitor.error ? serverMonitor.settings.offlineColor : serverMonitor.settings.popupSecondaryTextColor
                }

                Flickable {
                    id: list
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(contentHeight, serverMonitor.settings.maxListHeight,
                        Math.max(80, serverMonitor.Screen.desktopAvailableHeight - 124))
                    visible: !popup.editing && serverMonitor.results.length > 0
                    clip: true
                    contentHeight: rows.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}

                    Column {
                        id: rows
                        width: list.width
                        topPadding: 4
                        bottomPadding: 4

                        Repeater {
                            model: serverMonitor.results

                            delegate: ItemDelegate {
                                id: serverRow
                                required property var modelData
                                required property int index
                                readonly property bool offline: modelData.status === "Offline"
                                readonly property bool hasWarning: serverMonitor.warning(modelData)
                                readonly property string status: offline ? qsTr("Offline")
                                    : hasWarning ? qsTr("Online with certificate warning") : qsTr("Online")
                                readonly property bool canOpen: /^https?:\/\//i.test(modelData.url)

                                objectName: "serverRow" + index
                                width: rows.width
                                padding: 10
                                leftPadding: 16
                                rightPadding: 16
                                hoverEnabled: true
                                Accessible.name: qsTr("%1, %2").arg(modelData.name).arg(status)
                                Accessible.description: serverMonitor.details(modelData)
                                onClicked: {
                                    if (canOpen) {
                                        Qt.openUrlExternally(modelData.url)
                                        popup.close()
                                    }
                                }

                                // A HoverHandler stays hovered when the mouse is over the edit button
                                HoverHandler {
                                    id: rowHover
                                    cursorShape: serverRow.canOpen ? Qt.PointingHandCursor : Qt.ArrowCursor
                                }

                                background: Rectangle {
                                    color: rowHover.hovered || serverRow.visualFocus
                                        ? serverMonitor.settings.popupHoverColor : "transparent"
                                }

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.leftMargin: 16
                                    anchors.rightMargin: 16
                                    height: 1
                                    visible: serverRow.index > 0
                                    color: serverMonitor.settings.popupDividerColor
                                }

                                contentItem: ColumnLayout {
                                    spacing: 3
                                    RowLayout {
                                        Layout.fillWidth: true
                                        PopupText {
                                            Layout.fillWidth: true
                                            text: serverRow.modelData.name
                                            font: serverMonitor.settings.popupStrongFont
                                            elide: Text.ElideRight
                                        }
                                        IconButton {
                                            objectName: "edit"
                                            // Prevents the button from making the row higher
                                            Layout.topMargin: -6
                                            Layout.bottomMargin: -6
                                            visible: serverRow.modelData.saved && (rowHover.hovered || serverRow.visualFocus || visualFocus)
                                            text: serverMonitor.settings.editIcon
                                            Accessible.name: qsTr("Edit %1").arg(serverRow.modelData.name)
                                            onClicked: serverMonitor.openForm(serverRow.modelData.url, serverRow.modelData.name)
                                        }
                                        StatusMark {
                                            ring: serverRow.offline || serverRow.hasWarning
                                            ink: serverRow.offline ? serverMonitor.settings.offlineColor
                                                : serverRow.hasWarning ? serverMonitor.settings.warningColor : serverMonitor.settings.onlineColor
                                        }
                                    }
                                    PopupText {
                                        Layout.fillWidth: true
                                        text: serverMonitor.details(serverRow.modelData)
                                        font: serverMonitor.settings.popupSmallFont
                                        color: serverMonitor.settings.popupSecondaryTextColor
                                        wrapMode: Text.Wrap
                                    }
                                }
                            }
                        }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: 16
                    visible: popup.editing
                    spacing: 8

                    TextField {
                        id: urlField
                        objectName: "url"
                        ContextMenu.menu: null
                        Layout.fillWidth: true
                        placeholderText: qsTr("Address")
                        onAccepted: serverMonitor.saveServer()
                    }

                    RowLayout {
                        spacing: 8

                        TextField {
                            id: nameField
                            objectName: "name"
                            ContextMenu.menu: null
                            Layout.fillWidth: true
                            placeholderText: qsTr("Name")
                            onAccepted: serverMonitor.saveServer()
                        }
                        IconButton {
                            objectName: "remove"
                            visible: popup.editedUrl !== ""
                            text: serverMonitor.settings.removeIcon
                            Accessible.name: qsTr("Delete server")
                            onClicked: {
                                monitor.removeServer(popup.editedUrl, popup.editedName)
                                popup.editing = false
                            }
                        }
                    }

                    RowLayout {
                        Layout.topMargin: 8
                        spacing: 8

                        Button {
                            objectName: "save"
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            text: qsTr("Save")
                            highlighted: true
                            enabled: urlField.text.trim() !== ""
                            onClicked: serverMonitor.saveServer()
                        }
                        Button {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            text: qsTr("Cancel")
                            onClicked: popup.editing = false
                        }
                    }
                }

                Rectangle {
                    visible: !popup.editing
                    Layout.fillWidth: true
                    Layout.leftMargin: 1
                    Layout.rightMargin: 1
                    Layout.bottomMargin: 1
                    implicitHeight: 40
                    bottomLeftRadius: serverMonitor.settings.popupRadius - 1
                    bottomRightRadius: serverMonitor.settings.popupRadius - 1
                    color: serverMonitor.settings.popupSecondaryBackgroundColor

                    Rectangle {
                        width: parent.width
                        height: 1
                        color: serverMonitor.settings.popupDividerColor
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 16
                        spacing: 8

                        FooterButton {
                            objectName: "refresh"
                            text: qsTr("Refresh")
                            enabled: monitor.configured && !monitor.loading
                            onClicked: serverMonitor.refresh()
                        }

                        FooterButton {
                            objectName: "add"
                            text: qsTr("Add server")
                            onClicked: serverMonitor.openForm("", "")
                        }

                        PopupText {
                            objectName: "checked"
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignRight
                            text: serverMonitor.checked ? qsTr("Checked at %1").arg(serverMonitor.checked) : ""
                            color: serverMonitor.settings.popupTertiaryTextColor
                            font: serverMonitor.settings.popupSmallFont
                        }
                    }
                }
            }
        }
    }
}
