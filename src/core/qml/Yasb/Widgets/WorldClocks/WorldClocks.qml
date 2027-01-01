pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: worldClocks

    component Settings: QtObject {
        required property Theme theme

        property string icon: "\ue774"
        property int iconSize: theme.bar.iconFont.pixelSize
        property list<string> zones: ["UTC", "America/New_York", "Europe/London", "Asia/Tokyo"]
        property bool use24Hour: true
        property bool showUtcOffset: true
        property int workStartHour: 9
        property int workEndHour: 17
        property bool tooltip: true
        property int popupWidth: 340
        property string popupAlignment: "center"
        property color textColor: theme.colors.text
        property color workHourColor: theme.colors.accent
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
        property int popupIconSize: 14
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: worldClocks.theme
    }

    readonly property string edge: bar.edge
    property int hourShift: 0
    property var zoneEntries: []
    property string primaryLabel: ""

    function zoneShortName(zone: string): string {
        const parts = zone.split("/")
        return parts[parts.length - 1].replace(/_/g, " ")
    }

    function fallbackOffsetMinutes(zone: string): int {
        const table = {
            "UTC": 0,
            "Etc/UTC": 0,
            "GMT": 0,
            "America/New_York": -300,
            "America/Chicago": -360,
            "America/Denver": -420,
            "America/Los_Angeles": -480,
            "America/Toronto": -300,
            "America/Sao_Paulo": -180,
            "Europe/London": 0,
            "Europe/Paris": 60,
            "Europe/Berlin": 60,
            "Europe/Moscow": 180,
            "Asia/Dubai": 240,
            "Asia/Kolkata": 330,
            "Asia/Bangkok": 420,
            "Asia/Singapore": 480,
            "Asia/Shanghai": 480,
            "Asia/Tokyo": 540,
            "Asia/Seoul": 540,
            "Australia/Sydney": 600,
            "Pacific/Auckland": 720
        }
        return table.hasOwnProperty(zone) ? table[zone] : 0
    }

    function formatTimeParts(date: date, zone: string): var {
        let hour = 0
        let minute = 0
        let offsetText = ""
        let useIntl = false
        try {
            useIntl = (typeof Intl !== "undefined" && typeof Intl.DateTimeFormat === "function")
        } catch (e) {
            useIntl = false
        }

        if (useIntl) {
            try {
                const fmt = new Intl.DateTimeFormat("en-US", {
                    timeZone: zone,
                    hour: "2-digit",
                    minute: "2-digit",
                    hour12: false
                })
                const parts = fmt.formatToParts(date)
                for (let i = 0; i < parts.length; i++) {
                    if (parts[i].type === "hour")
                        hour = parseInt(parts[i].value, 10) % 24
                    else if (parts[i].type === "minute")
                        minute = parseInt(parts[i].value, 10)
                }
                const tzFmt = new Intl.DateTimeFormat("en-US", {
                    timeZone: zone,
                    timeZoneName: "shortOffset"
                })
                const tzParts = tzFmt.formatToParts(date)
                for (let j = 0; j < tzParts.length; j++) {
                    if (tzParts[j].type === "timeZoneName") {
                        offsetText = tzParts[j].value.replace("GMT", "UTC")
                        break
                    }
                }
                return { hour: hour, minute: minute, offset: offsetText || "UTC" }
            } catch (e) {
                // Fall through to offset table when zone is unsupported
            }
        }

        const offsetMin = fallbackOffsetMinutes(zone)
        const shiftedMs = date.getTime() + offsetMin * 60000
        const zDate = new Date(shiftedMs)
        hour = zDate.getUTCHours()
        minute = zDate.getUTCMinutes()
        const sign = offsetMin >= 0 ? "+" : "-"
        const absMin = Math.abs(offsetMin)
        const oh = Math.floor(absMin / 60)
        const om = absMin % 60
        offsetText = om === 0 ? `UTC${sign}${oh}` : `UTC${sign}${oh}:${String(om).padStart(2, "0")}`
        return { hour: hour, minute: minute, offset: offsetText }
    }

    function formatClock(hour: int, minute: int): string {
        const mm = String(minute).padStart(2, "0")
        if (settings.use24Hour)
            return `${String(hour).padStart(2, "0")}:${mm}`
        const suffix = hour >= 12 ? "PM" : "AM"
        const h12 = hour % 12 === 0 ? 12 : hour % 12
        return `${h12}:${mm} ${suffix}`
    }

    function refreshClocks() {
        const now = new Date(Date.now() + hourShift * 3600000)
        const list = settings.zones
        const entries = []
        for (let i = 0; i < list.length; i++) {
            const z = list[i]
            const parts = formatTimeParts(now, z)
            const inWork = parts.hour >= settings.workStartHour && parts.hour < settings.workEndHour
            entries.push({
                zone: z,
                label: zoneShortName(z),
                time: formatClock(parts.hour, parts.minute),
                offset: parts.offset,
                hour: parts.hour,
                inWorkHours: inWork
            })
        }
        zoneEntries = entries
        if (entries.length > 0)
            primaryLabel = `${entries[0].label} ${entries[0].time}`
        else
            primaryLabel = "UTC"
        const msToNextMin = 60000 - (Date.now() % 60000) + 50
        minuteTimer.interval = Math.max(1000, msToNextMin)
    }

    function placePopup() {
        popup.place(worldClocks, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
        } else {
            refreshClocks()
            placePopup()
            popup.open()
        }
    }

    implicitWidth: barRow.implicitWidth
    implicitHeight: barRow.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("World clocks: %1").arg(primaryLabel)
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()

    Component.onCompleted: refreshClocks()
    Component.onDestruction: popup.hide()

    Timer {
        id: minuteTimer

        interval: 60000
        repeat: true
        running: worldClocks.visible
        onTriggered: worldClocks.refreshClocks()
    }

    Connections {
        target: worldClocks.settings
        function onZonesChanged() { worldClocks.refreshClocks() }
        function onUse24HourChanged() { worldClocks.refreshClocks() }
        function onShowUtcOffsetChanged() { worldClocks.refreshClocks() }
        function onWorkStartHourChanged() { worldClocks.refreshClocks() }
        function onWorkEndHourChanged() { worldClocks.refreshClocks() }
    }

    Connections {
        target: worldClocks.Window.window
        function onVisibleChanged() {
            if (!worldClocks.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) worldClocks.placePopup() }
        function onYChanged() { if (popup.visible) worldClocks.placePopup() }
    }

    Connections {
        target: popup
        function onHeightChanged() { if (popup.visible) worldClocks.placePopup() }
    }

    Row {
        id: barRow

        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: worldClocks.settings.icon
            textFormat: Text.PlainText
            color: worldClocks.settings.textColor
            font.family: worldClocks.settings.iconFont.family
            font.weight: worldClocks.settings.iconFont.weight
            font.variableAxes: worldClocks.settings.iconFont.variableAxes
            font.pixelSize: worldClocks.settings.iconSize
        }

        Label {
            id: label

            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: !worldClocks.bar.vertical
            text: worldClocks.primaryLabel
            textFormat: Text.PlainText
            color: worldClocks.settings.textColor
            font: worldClocks.settings.font
        }
    }

    MouseArea {
        id: mouseArea

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: worldClocks.togglePopup()
    }

    ToolTip {
        popupType: Popup.Window
        visible: worldClocks.settings.tooltip && mouseArea.containsMouse && !popup.visible
        delay: 400
        text: qsTr("World Clocks (%1 zones)").arg(worldClocks.zoneEntries.length)
        x: worldClocks.edge === "left" ? worldClocks.width + worldClocks.settings.popupGap
            : worldClocks.edge === "right" ? -implicitWidth - worldClocks.settings.popupGap
            : (worldClocks.width - implicitWidth) / 2
        y: worldClocks.bar.vertical ? (worldClocks.height - implicitHeight) / 2
            : worldClocks.edge === "bottom" ? -implicitHeight - worldClocks.settings.popupGap
            : worldClocks.height + worldClocks.settings.popupGap
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        title: qsTr("World Clocks")
        width: worldClocks.settings.popupWidth
        height: popupContent.implicitHeight
        anchor: worldClocks
        font: worldClocks.settings.popupFont
        theme: worldClocks.theme
        backdropItem: surface
        enter: NumberAnimation {
            target: popup
            property: "reveal"
            to: 1
            duration: worldClocks.settings.popupOpenDuration
            easing.type: Easing.OutCubic
        }
        exit: NumberAnimation {
            target: popup
            property: "reveal"
            to: 0
            duration: worldClocks.settings.popupCloseDuration
            easing.type: Easing.InCubic
        }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }

        Rectangle {
            id: surface

            anchors.fill: parent
            radius: worldClocks.settings.popupRadius
            color: worldClocks.settings.popupColor
            border.width: 1
            border.color: worldClocks.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.9 + popup.reveal * 0.1
            transformOrigin: worldClocks.edge === "bottom" ? Item.Bottom
                : worldClocks.edge === "left" ? Item.Left
                : worldClocks.edge === "right" ? Item.Right : Item.Top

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

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("World Clocks")
                        textFormat: Text.PlainText
                        color: worldClocks.settings.popupTextColor
                        font: worldClocks.settings.popupTitleFont
                    }

                    Button {
                        visible: worldClocks.hourShift !== 0
                        text: qsTr("Now")
                        leftPadding: 10
                        rightPadding: 10
                        topPadding: 4
                        bottomPadding: 4
                        onClicked: {
                            worldClocks.hourShift = 0
                            offsetSlider.value = 0
                            worldClocks.refreshClocks()
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: worldClocks.settings.popupDividerColor
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: 12
                    spacing: 6

                    ListView {
                        id: zoneList

                        Layout.fillWidth: true
                        implicitHeight: Math.min(contentHeight, 260)
                        clip: true
                        spacing: 6
                        model: worldClocks.zoneEntries

                        delegate: Rectangle {
                            required property var modelData

                            width: ListView.view.width
                            implicitHeight: 46
                            radius: 6
                            color: worldClocks.settings.popupCardColor
                            border.width: 1
                            border.color: modelData.inWorkHours
                                ? worldClocks.settings.workHourColor
                                : worldClocks.settings.popupCardBorderColor

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                spacing: 8

                                Rectangle {
                                    implicitWidth: 8
                                    implicitHeight: 8
                                    radius: 4
                                    color: modelData.inWorkHours
                                        ? worldClocks.settings.workHourColor
                                        : worldClocks.settings.popupTertiaryTextColor
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.label
                                        textFormat: Text.PlainText
                                        elide: Text.ElideRight
                                        color: worldClocks.settings.popupTextColor
                                        font: worldClocks.settings.popupFont
                                    }

                                    Text {
                                        visible: worldClocks.settings.showUtcOffset
                                        text: modelData.offset
                                        textFormat: Text.PlainText
                                        color: worldClocks.settings.popupSecondaryTextColor
                                        font: worldClocks.settings.popupSmallFont
                                    }
                                }

                                Text {
                                    text: modelData.time
                                    textFormat: Text.PlainText
                                    color: modelData.inWorkHours
                                        ? worldClocks.settings.workHourColor
                                        : worldClocks.settings.popupTextColor
                                    font: worldClocks.settings.popupFont
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        implicitHeight: 1
                        color: worldClocks.settings.popupDividerColor
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 4

                        Text {
                            Layout.fillWidth: true
                            text: qsTr("Meeting shift")
                            textFormat: Text.PlainText
                            color: worldClocks.settings.popupSecondaryTextColor
                            font: worldClocks.settings.popupSmallFont
                        }

                        Text {
                            text: worldClocks.hourShift === 0
                                ? qsTr("Live")
                                : (worldClocks.hourShift > 0 ? `+${worldClocks.hourShift}h` : `${worldClocks.hourShift}h`)
                            textFormat: Text.PlainText
                            color: worldClocks.settings.popupTextColor
                            font: worldClocks.settings.popupSmallFont
                        }
                    }

                    Slider {
                        id: offsetSlider

                        Layout.fillWidth: true
                        from: -12
                        to: 12
                        stepSize: 1
                        snapMode: Slider.SnapAlways
                        value: worldClocks.hourShift
                        onMoved: {
                            worldClocks.hourShift = Math.round(value)
                            worldClocks.refreshClocks()
                        }
                    }
                }
            }
        }
    }
}
