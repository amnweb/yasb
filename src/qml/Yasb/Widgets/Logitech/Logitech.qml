pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: logitech

    component Settings: QtObject {
        required property Theme theme

        // An icon before the devices, in the color of the lowest battery level
        property string icon: ""
        // Show every device on the bar, or only the icon
        property bool showDevices: true
        // The label of each device on the bar. Placeholders: {name} {kind} {percent} {level}. Leave it empty to show
        // only the icons. If a device doesn't report a percentage, {percent} is replaced by its level.
        property string label: "{percent}%"
        property string alternateLabel: "{name} {percent}%"
        // Text for devices that don't report a level while they are charging
        property string chargingText: "charging"
        // Custom names for devices, for example ({ "Wireless Mouse MX Master 3": "Mouse" })
        property var deviceAliases: ({})
        // Names of devices that are not shown on the bar, for example ["MX Keys Wireless Keyboard"]. They are still
        // listed in the popup.
        property list<string> hiddenDevices: []
        // Keep devices on the bar if they are turned off, asleep or out of range. They are dimmed and show their last
        // level.
        property bool showOffline: true
        property real offlineOpacity: 0.5
        // Hide the widget if there is no device to show on the bar
        property bool hideEmpty: true
        // Show the devices and their battery levels in a tooltip
        property bool tooltip: true
        // The highest percentage for each status
        property int criticalThreshold: 10
        property int lowThreshold: 25
        property int iconSize: theme.bar.iconFont.pixelSize
        // Icons for the types of devices, and the icon for all other types
        property var deviceIcons: ({
                mouse: "\ue962",
                keyboard: "\ue765",
                numpad: "\ue765",
                touchpad: "\uefa5",
                trackball: "\ue962",
                presenter: "\ue7f4",
                remote: "\ue7f4",
                headset: "\ue95b",
                gamepad: "\ue7fc",
                joystick: "\ue7fc",
                "steering wheel": "\ue7fc",
                speaker: "\ue7f5",
                webcam: "\ue722"
            })
        property string genericIcon: "\ue772"
        // Blink the icon while a device is charging
        property bool blinkCharging: true
        property int blinkInterval: 500
        property int popupWidth: 320
        // Alignment of the popup with the widget: left, center or right. On a vertical bar: top, center or bottom.
        property string popupAlignment: "center"
        // If the list of devices is higher than this, it can be scrolled
        property int maxListHeight: 320
        // Battery icons in the popup for up to 10, 30, 60, 90 and 100 percent
        property list<string> batteryIcons: ["\ueba0", "\ueba2", "\ueba5", "\ueba8", "\uebaa"]
        property string refreshIcon: "\ue72c"

        // Text on the bar. By default it uses the color of the theme and the font of the bar. Properties set in font
        // override the bar's font.
        property color textColor: theme.colors.text
        property font font
        // Icons use the icon font of the theme. Properties set here override it.
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
        // Colors of the icons and labels, depending on the battery level
        property color criticalColor: theme.colors.critical
        property color lowColor: theme.colors.warning
        property color normalColor: textColor
        property color chargingColor: theme.colors.success
        // The popup. Defaults to the colors of the theme.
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
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
        property int deviceIconSize: 20
        property int batteryIconSize: 16
        property int popupIconSize: 14
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: logitech.theme
    }

    property bool showAlternate: false

    readonly property string edge: bar.edge
    readonly property list<BarDevice> devices: {
        const items = []
        for (let i = 0; i < barDevices.count; i++) {
            const device = barDevices.itemAt(i) as BarDevice
            if (device)
                items.push(device)
        }
        return items
    }
    readonly property int shownCount: devices.filter(device => device.onBar).length
    readonly property bool shown: settings.icon !== "" || shownCount > 0 || !settings.hideEmpty
    // The devices used for the single icon: connected and not hidden
    readonly property list<BarDevice> counted: devices.filter(device => device.online && !settings.hiddenDevices.includes(device.name))
    readonly property string iconStatus: counted.some(device => device.status === "critical") ? "critical"
        : counted.some(device => device.status === "low") ? "low" : "normal"

    function displayName(name: string): string {
        return settings.deviceAliases[name] ?? name
    }

    function deviceIcon(kind: string): string {
        return settings.deviceIcons[kind] ?? settings.genericIcon
    }

    function onBar(name: string, online: bool): bool {
        return settings.showDevices && (online || settings.showOffline) && !settings.hiddenDevices.includes(name)
    }

    // critical, low or normal
    function status(percent: int, level: string): string {
        if (percent >= 0)
            return percent <= settings.criticalThreshold ? "critical" : percent <= settings.lowThreshold ? "low" : "normal"
        return level === "critical" || level === "low" ? level : "normal"
    }

    function statusColor(value: string): color {
        return value === "critical" ? settings.criticalColor : value === "low" ? settings.lowColor : settings.normalColor
    }

    function percentText(percent: int, level: string, charging: bool): string {
        return percent >= 0 ? String(percent) : level || (charging ? settings.chargingText : "?")
    }

    function format(template: string, name: string, kind: string, percent: int, level: string, charging: bool): string {
        if (template === "")
            return ""
        const values = {
            name: displayName(name),
            kind: kind,
            // In this case the icon blinks instead
            percent: percent < 0 && !level && charging && deviceIcon(kind) !== "" ? "" : percentText(percent, level, charging),
            level: level
        }
        // If the device only reports a level, "{percent}%" is shown as "low" and not as "low%"
        const text = template.replace(/\{(\w+)\}/g, (match, key) => values[key] ?? match)
        return percent >= 0 ? text : text.replace(`${values.percent}%`, values.percent).trim()
    }

    function batteryIcon(percent: int): string {
        const ceilings = [10, 30, 60, 90]
        const band = ceilings.findIndex(ceiling => percent <= ceiling)
        return settings.batteryIcons[Math.min(band < 0 ? 4 : band, settings.batteryIcons.length - 1)] ?? ""
    }

    function statusLine(connection: string, online: bool, charging: bool, full: bool): string {
        if (!online)
            return qsTr("Offline, last reading")
        const parts = [({ receiver: qsTr("Receiver"), bluetooth: qsTr("Bluetooth"), usb: qsTr("USB") })[connection] ?? connection]
        if (full)
            parts.push(qsTr("charged"))
        else if (charging)
            parts.push(qsTr("charging"))
        return parts.join(" \u00b7 ")
    }

    function tooltipText(): string {
        const lines = devices.map(device => device.summary)
        return lines.length > 0 ? lines.join("\n") : qsTr("No Logitech devices")
    }

    function placePopup() {
        popup.place(logitech, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
            return
        }
        placePopup()
        popup.open()
    }

    implicitWidth: shown ? row.implicitWidth : 0
    implicitHeight: shown ? row.implicitHeight : 0
    visible: shown
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Logitech devices")
    Accessible.description: tooltipText()
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()

    Component.onDestruction: popup.hide()

    LogitechMonitor {
        id: monitor
    }

    Connections {
        target: logitech.Window.window

        function onVisibleChanged() {
            if (!logitech.Window.window?.visible)
                popup.hide()
        }

        function onXChanged() {
            if (popup.visible)
                logitech.placePopup()
        }

        function onYChanged() {
            if (popup.visible)
                logitech.placePopup()
        }
    }

    Connections {
        target: popup

        function onHeightChanged() {
            if (popup.visible)
                logitech.placePopup()
        }
    }

    component Glyph: Text {
        id: glyph

        property font iconFont: logitech.settings.iconFont

        textFormat: Text.PlainText
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        font.family: glyph.iconFont.family
        font.weight: glyph.iconFont.weight
        font.variableAxes: glyph.iconFont.variableAxes
    }

    component BlinkingGlyph: Glyph {
        id: blinking

        required property color steadyColor
        required property color blinkColor
        required property bool blinking
        property bool blinkOn: true

        Layout.alignment: Qt.AlignCenter
        Layout.preferredWidth: logitech.settings.iconSize
        Layout.preferredHeight: logitech.settings.iconSize
        visible: text !== ""
        color: blinkOn ? steadyColor : blinkColor
        font.pixelSize: logitech.settings.iconSize

        Behavior on color {
            ColorAnimation { duration: Math.min(150, logitech.settings.blinkInterval / 2) }
        }

        // Only blink while charging, not when the battery is full and still connected
        Timer {
            interval: logitech.settings.blinkInterval
            repeat: true
            running: blinking.visible && blinking.blinking && logitech.settings.blinkCharging
            onRunningChanged: {
                if (!running)
                    blinking.blinkOn = true
            }
            onTriggered: blinking.blinkOn = !blinking.blinkOn
        }
    }

    component BarDevice: RowLayout {
        id: barDevice

        required property string name
        required property string kind
        required property bool online
        required property int percent
        required property string level
        required property bool charging

        readonly property bool onBar: logitech.onBar(name, online)
        readonly property string status: logitech.status(percent, level)
        readonly property color color: charging ? logitech.settings.chargingColor : logitech.statusColor(status)
        readonly property string summary: {
            const reading = percent >= 0 ? `${percent}%` : level || (charging ? logitech.settings.chargingText : qsTr("unknown"))
            const state = !online ? qsTr(" (offline)") : charging && reading !== logitech.settings.chargingText ? qsTr(" (charging)") : ""
            return `${logitech.displayName(name)}: ${reading}${state}`
        }

        objectName: "device"
        Layout.alignment: Qt.AlignCenter
        spacing: 4
        visible: onBar
        opacity: online ? 1 : logitech.settings.offlineOpacity

        BlinkingGlyph {
            objectName: "icon"
            text: logitech.deviceIcon(barDevice.kind)
            steadyColor: barDevice.color
            blinkColor: logitech.settings.textColor
            blinking: barDevice.charging
        }

        Label {
            objectName: "label"
            visible: text !== "" && !logitech.bar.vertical
            text: logitech.format(logitech.showAlternate ? logitech.settings.alternateLabel : logitech.settings.label,
                barDevice.name, barDevice.kind, barDevice.percent, barDevice.level, barDevice.charging)
            textFormat: Text.PlainText
            color: barDevice.status === "normal" ? logitech.settings.textColor : barDevice.color
            font: logitech.settings.font
        }
    }

    GridLayout {
        id: row

        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        flow: logitech.bar.vertical ? GridLayout.TopToBottom : GridLayout.LeftToRight
        columnSpacing: 10
        rowSpacing: 10

        BlinkingGlyph {
            objectName: "barIcon"
            text: logitech.settings.icon
            steadyColor: logitech.statusColor(logitech.iconStatus)
            blinkColor: logitech.settings.chargingColor
            blinking: logitech.counted.some(device => device.charging)
        }

        Repeater {
            id: barDevices

            objectName: "barDevices"
            model: monitor.devices

            delegate: BarDevice {}
        }

        // Shown if hideEmpty is off and there is no device on the bar
        Glyph {
            objectName: "emptyIcon"
            Layout.alignment: Qt.AlignCenter
            visible: logitech.shownCount === 0 && logitech.settings.icon === ""
            Layout.preferredWidth: logitech.settings.iconSize
            Layout.preferredHeight: logitech.settings.iconSize
            text: logitech.settings.genericIcon
            color: logitech.settings.textColor
            opacity: logitech.settings.offlineOpacity
            font.pixelSize: logitech.settings.iconSize
        }
    }

    MouseArea {
        id: area

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            if (mouse.button === Qt.LeftButton)
                logitech.togglePopup()
            else
                logitech.showAlternate = !logitech.showAlternate
        }
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: logitech.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: logitech.tooltipText()
        // On the side facing away from the screen edge
        x: logitech.edge === "left" ? logitech.width + 6 : logitech.edge === "right" ? -implicitWidth - 6 : (logitech.width - implicitWidth) / 2
        y: logitech.bar.vertical ? (logitech.height - implicitHeight) / 2 : logitech.edge === "bottom" ? -implicitHeight - 6 : logitech.height + 6
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        objectName: "popup"
        title: "Logitech"
        width: logitech.settings.popupWidth
        height: popupContent.implicitHeight
        anchor: logitech
        font: logitech.settings.popupFont
        theme: logitech.theme
        backdropItem: surface
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: logitech.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: logitech.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }

        Rectangle {
            id: surface

            anchors.fill: parent
            radius: logitech.settings.popupRadius
            color: logitech.settings.popupColor
            border.width: 1
            border.color: logitech.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: logitech.edge === "bottom" ? Item.Bottom : logitech.edge === "left" ? Item.Left
                : logitech.edge === "right" ? Item.Right : Item.Top

            ColumnLayout {
                id: popupContent

                width: parent.width
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 10
                    Layout.topMargin: 12
                    Layout.bottomMargin: 10

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Logitech devices")
                        font: logitech.settings.popupTitleFont
                        color: logitech.settings.popupTextColor
                    }

                    Item {
                        objectName: "refresh"
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
                        visible: monitor.devices.count > 0
                        enabled: !monitor.loading
                        opacity: enabled ? 1 : 0.4
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Read the batteries now")
                        Accessible.onPressAction: monitor.refresh()
                        ToolTip.visible: refreshArea.containsMouse
                        ToolTip.delay: 500
                        ToolTip.text: qsTr("Read the batteries now")

                        Rectangle {
                            anchors.fill: parent
                            radius: 4
                            color: refreshArea.containsMouse ? logitech.settings.popupHoverColor : "transparent"
                        }

                        Glyph {
                            anchors.fill: parent
                            text: logitech.settings.refreshIcon
                            color: logitech.settings.popupTextColor
                            iconFont: logitech.settings.popupIconFont
                            font.pixelSize: logitech.settings.popupIconSize
                        }

                        MouseArea {
                            id: refreshArea

                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: monitor.refresh()
                        }
                    }
                }

                LoadingLine {
                    objectName: "loading"
                    Layout.fillWidth: true
                    running: monitor.loading
                    trackColor: logitech.settings.popupDividerColor
                }

                Text {
                    objectName: "placeholder"
                    Layout.fillWidth: true
                    Layout.topMargin: 24
                    Layout.bottomMargin: 24
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    visible: monitor.devices.count === 0
                    text: qsTr("No Logitech device with a battery found. A device that is asleep shows up when it wakes.")
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignHCenter
                    color: logitech.settings.popupTertiaryTextColor
                    font: logitech.settings.popupFont
                }

                Flickable {
                    id: list

                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(contentHeight, logitech.settings.maxListHeight)
                    Layout.margins: 6
                    visible: monitor.devices.count > 0
                    clip: true
                    contentHeight: rows.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}

                    Column {
                        id: rows

                        width: list.width
                        spacing: 2

                        Repeater {
                            objectName: "popupDevices"
                            model: monitor.devices

                            delegate: Item {
                                id: device

                                required property string name
                                required property string kind
                                required property string connection
                                required property bool online
                                required property int percent
                                required property string level
                                required property bool charging
                                required property bool full

                                width: parent?.width ?? 0
                                height: 52
                                opacity: online ? 1 : logitech.settings.offlineOpacity
                                Accessible.role: Accessible.ListItem
                                Accessible.name: `${logitech.displayName(name)}, ${logitech.percentText(percent, level, charging)}${percent >= 0 ? "%" : ""}, ${status.text}`

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    spacing: 12

                                    Glyph {
                                        Layout.preferredWidth: 20
                                        Layout.preferredHeight: 20
                                        text: logitech.deviceIcon(device.kind)
                                        color: logitech.settings.popupTextColor
                                        iconFont: logitech.settings.popupIconFont
                                        font.pixelSize: logitech.settings.deviceIconSize
                                    }

                                    Column {
                                        Layout.fillWidth: true

                                        Text {
                                            width: parent.width
                                            text: logitech.displayName(device.name)
                                            textFormat: Text.PlainText
                                            elide: Text.ElideRight
                                            color: logitech.settings.popupTextColor
                                            font: logitech.settings.popupFont
                                        }

                                        Text {
                                            id: status

                                            objectName: "status"
                                            width: parent.width
                                            text: logitech.statusLine(device.connection, device.online, device.charging, device.full)
                                            textFormat: Text.PlainText
                                            elide: Text.ElideRight
                                            color: logitech.settings.popupSecondaryTextColor
                                            font: logitech.settings.popupSmallFont
                                        }
                                    }

                                    Text {
                                        objectName: "battery"
                                        text: device.percent >= 0 ? `${device.percent}%` : logitech.percentText(device.percent, device.level, device.charging)
                                        color: logitech.status(device.percent, device.level) === "normal"
                                            ? logitech.settings.popupSecondaryTextColor
                                            : logitech.statusColor(logitech.status(device.percent, device.level))
                                        font: logitech.settings.popupSmallFont
                                    }

                                    Glyph {
                                        visible: device.percent >= 0
                                        text: logitech.batteryIcon(device.percent)
                                        color: device.charging ? logitech.settings.chargingColor : logitech.settings.popupTextColor
                                        iconFont: logitech.settings.popupIconFont
                                        font.pixelSize: logitech.settings.batteryIconSize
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
