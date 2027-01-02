pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: prayerTimes

    component Settings: QtObject {
        required property Theme theme

        property string icon: "\ue706"
        property int iconSize: theme.bar.iconFont.pixelSize
        property real latitude: 28.6139
        property real longitude: 77.2090
        property string method: "MWL"
        property bool showNextOnly: true
        property bool use24Hour: false
        property bool tooltip: true
        property int popupWidth: 300
        property string popupAlignment: "center"
        property color textColor: theme.colors.text
        property color nextPrayerColor: theme.colors.accent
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
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: prayerTimes.theme
    }

    readonly property string edge: bar.edge
    property var schedule: []
    property string nextPrayerName: ""
    property string nextPrayerTime: ""
    property string countdownText: ""

    function dtr(d: real): real { return d * Math.PI / 180.0 }
    function rtd(r: real): real { return r * 180.0 / Math.PI }
    function sinD(d: real): real { return Math.sin(dtr(d)) }
    function cosD(d: real): real { return Math.cos(dtr(d)) }
    function tanD(d: real): real { return Math.tan(dtr(d)) }
    function asinD(x: real): real { return rtd(Math.asin(Math.max(-1, Math.min(1, x)))) }
    function acosD(x: real): real { return rtd(Math.acos(Math.max(-1, Math.min(1, x)))) }
    function atan2D(y: real, x: real): real { return rtd(Math.atan2(y, x)) }
    function acotD(x: real): real { return rtd(Math.atan(1.0 / x)) }

    function fixAngle(a: real): real {
        let v = a - 360.0 * Math.floor(a / 360.0)
        return v < 0 ? v + 360.0 : v
    }

    function fixHour(h: real): real {
        let v = h - 24.0 * Math.floor(h / 24.0)
        return v < 0 ? v + 24.0 : v
    }

    function julianDate(year: int, month: int, day: int): real {
        let y = year
        let m = month
        if (m <= 2) {
            y -= 1
            m += 12
        }
        const a = Math.floor(y / 100)
        const b = 2 - a + Math.floor(a / 4)
        return Math.floor(365.25 * (y + 4716)) + Math.floor(30.6001 * (m + 1)) + day + b - 1524.5
    }

    function sunPosition(jd: real): var {
        const d = jd - 2451545.0
        const g = fixAngle(357.529 + 0.98560028 * d)
        const q = fixAngle(280.459 + 0.98564736 * d)
        const l = fixAngle(q + 1.915 * sinD(g) + 0.020 * sinD(2 * g))
        const e = 23.439 - 0.00000036 * d
        const ra = atan2D(cosD(e) * sinD(l), cosD(l)) / 15.0
        const eqt = q / 15.0 - fixHour(ra)
        const decl = asinD(sinD(e) * sinD(l))
        return { declination: decl, equation: eqt }
    }

    function methodParams(methodName: string): var {
        const methods = {
            "MWL": { fajr: 18.0, isha: 17.0, ishaMinutes: 0 },
            "ISNA": { fajr: 15.0, isha: 15.0, ishaMinutes: 0 },
            "Egypt": { fajr: 19.5, isha: 17.5, ishaMinutes: 0 },
            "Makkah": { fajr: 18.5, isha: 0.0, ishaMinutes: 90 },
            "Karachi": { fajr: 18.0, isha: 18.0, ishaMinutes: 0 }
        }
        return methods.hasOwnProperty(methodName) ? methods[methodName] : methods["MWL"]
    }

    function hourAngleTime(jd: real, angle: real, timeRef: real, direction: real, lat: real): real {
        const sp = sunPosition(jd + timeRef)
        const num = -sinD(angle) - sinD(sp.declination) * sinD(lat)
        const den = cosD(sp.declination) * cosD(lat)
        const ratio = Math.max(-1, Math.min(1, num / den))
        const t = acosD(ratio) / 15.0
        const dhuhr = fixHour(12.0 - sp.equation)
        return dhuhr + (direction < 0 ? -t : t)
    }

    function formatMinutes(totalMinutes: int): string {
        const norm = ((totalMinutes % 1440) + 1440) % 1440
        const h = Math.floor(norm / 60)
        const m = norm % 60
        const mm = String(m).padStart(2, "0")
        if (settings.use24Hour)
            return `${String(h).padStart(2, "0")}:${mm}`
        const suffix = h >= 12 ? "PM" : "AM"
        const h12 = h % 12 === 0 ? 12 : h % 12
        return `${h12}:${mm} ${suffix}`
    }

    function computeSchedule() {
        const now = new Date()
        const tzOffsetHours = -now.getTimezoneOffset() / 60.0
        const jd = julianDate(now.getFullYear(), now.getMonth() + 1, now.getDate()) - settings.longitude / (15.0 * 24.0)
        const params = methodParams(settings.method)
        const lat = settings.latitude

        const dhuhrUtc = fixHour(12.0 - sunPosition(jd + 0.5).equation)
        const fajrUtc = hourAngleTime(jd, params.fajr, 5.0 / 24.0, -1, lat)
        const sunriseUtc = hourAngleTime(jd, 0.833, 6.0 / 24.0, -1, lat)
        const sunsetUtc = hourAngleTime(jd, 0.833, 18.0 / 24.0, 1, lat)

        const spAsr = sunPosition(jd + 13.0 / 24.0)
        const asrAngle = -acotD(1.0 + tanD(Math.abs(lat - spAsr.declination)))
        const asrUtc = hourAngleTime(jd, asrAngle, 13.0 / 24.0, 1, lat)

        const maghribUtc = sunsetUtc
        const ishaUtc = params.ishaMinutes > 0
            ? maghribUtc + params.ishaMinutes / 60.0
            : hourAngleTime(jd, params.isha, 18.0 / 24.0, 1, lat)

        const shift = tzOffsetHours - settings.longitude / 15.0
        const rawTimes = [
            { name: "Fajr", hours: fixHour(fajrUtc + shift) },
            { name: "Sunrise", hours: fixHour(sunriseUtc + shift) },
            { name: "Dhuhr", hours: fixHour(dhuhrUtc + shift) },
            { name: "Asr", hours: fixHour(asrUtc + shift) },
            { name: "Maghrib", hours: fixHour(maghribUtc + shift) },
            { name: "Isha", hours: fixHour(ishaUtc + shift) }
        ]

        const nowMin = now.getHours() * 60 + now.getMinutes()
        let nextIdx = 0
        let foundNext = false
        for (let i = 0; i < rawTimes.length; i++) {
            const mins = Math.round(rawTimes[i].hours * 60) % 1440
            if (mins > nowMin && rawTimes[i].name !== "Sunrise") {
                nextIdx = i
                foundNext = true
                break
            }
        }
        const entries = []
        for (let j = 0; j < rawTimes.length; j++) {
            const m = Math.round(rawTimes[j].hours * 60) % 1440
            entries.push({
                name: rawTimes[j].name,
                minutes: m,
                formatted: formatMinutes(m),
                isNext: j === nextIdx
            })
        }
        schedule = entries
        const target = entries[nextIdx]
        nextPrayerName = target.name
        nextPrayerTime = target.formatted
        let diffMin = target.minutes - nowMin
        if (!foundNext || diffMin < 0)
            diffMin += 1440
        const dh = Math.floor(diffMin / 60)
        const dm = diffMin % 60
        countdownText = dh > 0 ? `${dh}h ${dm}m` : `${dm}m`
    }

    function placePopup() {
        popup.place(prayerTimes, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
        } else {
            computeSchedule()
            placePopup()
            popup.open()
        }
    }

    implicitWidth: barRow.implicitWidth
    implicitHeight: barRow.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("%1 at %2").arg(nextPrayerName).arg(nextPrayerTime)
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()

    Component.onCompleted: computeSchedule()
    Component.onDestruction: popup.hide()

    Timer {
        interval: 60000
        repeat: true
        running: prayerTimes.visible
        onTriggered: prayerTimes.computeSchedule()
    }

    Connections {
        target: prayerTimes.settings
        function onLatitudeChanged() { prayerTimes.computeSchedule() }
        function onLongitudeChanged() { prayerTimes.computeSchedule() }
        function onMethodChanged() { prayerTimes.computeSchedule() }
        function onUse24HourChanged() { prayerTimes.computeSchedule() }
    }

    Connections {
        target: prayerTimes.Window.window
        function onVisibleChanged() {
            if (!prayerTimes.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) prayerTimes.placePopup() }
        function onYChanged() { if (popup.visible) prayerTimes.placePopup() }
    }

    Connections {
        target: popup
        function onHeightChanged() { if (popup.visible) prayerTimes.placePopup() }
    }

    Row {
        id: barRow

        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: prayerTimes.settings.icon
            textFormat: Text.PlainText
            color: prayerTimes.settings.nextPrayerColor
            font.family: prayerTimes.settings.iconFont.family
            font.weight: prayerTimes.settings.iconFont.weight
            font.variableAxes: prayerTimes.settings.iconFont.variableAxes
            font.pixelSize: prayerTimes.settings.iconSize
        }

        Label {
            id: label

            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: !prayerTimes.bar.vertical
            text: prayerTimes.settings.showNextOnly
                ? `${prayerTimes.nextPrayerName} ${prayerTimes.nextPrayerTime}`
                : `${prayerTimes.nextPrayerName} in ${prayerTimes.countdownText}`
            textFormat: Text.PlainText
            color: prayerTimes.settings.textColor
            font: prayerTimes.settings.font
        }
    }

    MouseArea {
        id: mouseArea

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: prayerTimes.togglePopup()
    }

    ToolTip {
        popupType: Popup.Window
        visible: prayerTimes.settings.tooltip && mouseArea.containsMouse && !popup.visible
        delay: 400
        text: qsTr("Next: %1 at %2 (%3)").arg(prayerTimes.nextPrayerName).arg(prayerTimes.nextPrayerTime).arg(prayerTimes.countdownText)
        x: prayerTimes.edge === "left" ? prayerTimes.width + prayerTimes.settings.popupGap
            : prayerTimes.edge === "right" ? -implicitWidth - prayerTimes.settings.popupGap
            : (prayerTimes.width - implicitWidth) / 2
        y: prayerTimes.bar.vertical ? (prayerTimes.height - implicitHeight) / 2
            : prayerTimes.edge === "bottom" ? -implicitHeight - prayerTimes.settings.popupGap
            : prayerTimes.height + prayerTimes.settings.popupGap
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        title: qsTr("Prayer Times")
        width: prayerTimes.settings.popupWidth
        height: popupContent.implicitHeight
        anchor: prayerTimes
        font: prayerTimes.settings.popupFont
        theme: prayerTimes.theme
        backdropItem: surface
        enter: NumberAnimation {
            target: popup
            property: "reveal"
            to: 1
            duration: prayerTimes.settings.popupOpenDuration
            easing.type: Easing.OutCubic
        }
        exit: NumberAnimation {
            target: popup
            property: "reveal"
            to: 0
            duration: prayerTimes.settings.popupCloseDuration
            easing.type: Easing.InCubic
        }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }

        Rectangle {
            id: surface

            anchors.fill: parent
            radius: prayerTimes.settings.popupRadius
            color: prayerTimes.settings.popupColor
            border.width: 1
            border.color: prayerTimes.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.9 + popup.reveal * 0.1
            transformOrigin: prayerTimes.edge === "bottom" ? Item.Bottom
                : prayerTimes.edge === "left" ? Item.Left
                : prayerTimes.edge === "right" ? Item.Right : Item.Top

            ColumnLayout {
                id: popupContent

                width: parent.width
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.topMargin: 12
                    Layout.bottomMargin: 10

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Prayer Times")
                        textFormat: Text.PlainText
                        color: prayerTimes.settings.popupTextColor
                        font: prayerTimes.settings.popupTitleFont
                    }

                    Text {
                        text: prayerTimes.settings.method
                        textFormat: Text.PlainText
                        color: prayerTimes.settings.popupSecondaryTextColor
                        font: prayerTimes.settings.popupSmallFont
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: prayerTimes.settings.popupDividerColor
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: 12
                    spacing: 6

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 42
                        radius: 6
                        color: prayerTimes.settings.popupCardColor
                        border.width: 1
                        border.color: prayerTimes.settings.nextPrayerColor

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12

                            Text {
                                Layout.fillWidth: true
                                text: qsTr("Next: %1").arg(prayerTimes.nextPrayerName)
                                textFormat: Text.PlainText
                                color: prayerTimes.settings.nextPrayerColor
                                font: prayerTimes.settings.popupFont
                            }

                            Text {
                                text: qsTr("in %1").arg(prayerTimes.countdownText)
                                textFormat: Text.PlainText
                                color: prayerTimes.settings.popupSecondaryTextColor
                                font: prayerTimes.settings.popupSmallFont
                            }
                        }
                    }

                    ListView {
                        Layout.fillWidth: true
                        implicitHeight: contentHeight
                        interactive: false
                        spacing: 4
                        model: prayerTimes.schedule

                        delegate: Rectangle {
                            required property var modelData

                            width: ListView.view.width
                            implicitHeight: 34
                            radius: 6
                            color: modelData.isNext
                                ? prayerTimes.settings.popupCardColor
                                : "transparent"
                            border.width: modelData.isNext ? 1 : 0
                            border.color: prayerTimes.settings.popupCardBorderColor

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12

                                Text {
                                    Layout.fillWidth: true
                                    text: modelData.name
                                    textFormat: Text.PlainText
                                    color: modelData.isNext
                                        ? prayerTimes.settings.nextPrayerColor
                                        : prayerTimes.settings.popupTextColor
                                    font: prayerTimes.settings.popupFont
                                }

                                Text {
                                    text: modelData.formatted
                                    textFormat: Text.PlainText
                                    color: modelData.isNext
                                        ? prayerTimes.settings.nextPrayerColor
                                        : prayerTimes.settings.popupSecondaryTextColor
                                    font: prayerTimes.settings.popupFont
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
