pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Label {
    id: clock

    component Icons: QtObject {
        property string timer
        property string alarm
        property string pause
        property string resume
        property string cancel
        property string previous
        property string next
        property string remove
    }

    component Settings: QtObject {
        required property Theme theme

        property string format: "HH:mm"
        property string alternateFormat: "ddd d MMM yyyy  HH:mm"
        property string locale: ""
        // The first one is shown on the bar until you select another one in the popup. Leave it empty for local time.
        property var timeZones: []
        // Show the name of the city in a tooltip
        property bool tooltip: true
        property bool showWeekNumbers: false
        // If this is false, the popup only shows the calendar
        property bool showAlarms: true
        // Use "h:mm AP" for a 12-hour clock
        property string alarmFormat: "HH:mm"
        // Show the remaining time of the next timer next to the clock
        property bool showTimeLeft: true
        // Buttons for starting a timer, in minutes
        property list<int> timerMinutes: [5, 10, 15, 30]
        property int snoozeMinutes: 5
        // Play a sound every soundInterval milliseconds for soundSeconds seconds
        property bool sound: true
        property int soundSeconds: 60
        property int soundInterval: 3000
        // A custom WAV file, for example Qt.resolvedUrl("ding.wav")
        property url soundFile
        // The text of the clock uses the font of the bar. Properties set here override it.
        property font font
        // Font of the timer icon on the bar
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
        property int iconSize: theme.bar.iconFont.pixelSize
        readonly property Icons icons: Icons {
            timer: "\ue916"
            alarm: "\uea8f"
            pause: "\ue769"
            resume: "\ue768"
            cancel: "\ue711"
            previous: "\ue70e"
            next: "\ue70d"
            remove: "\ue74d"
        }
        property color accentColor: theme.colors.accent
        // Today in the calendar and the selected days of an alarm
        property color todayTextColor: theme.colors.textOnAccent
        property int popupWidth: 300
        property int popupHeight: 350
        // The popup. Defaults to the colors of the theme.
        property color popupColor: theme.popup.background
        property color popupBorderColor: theme.popup.border
        property color popupTextColor: theme.colors.text
        property color popupSecondaryTextColor: theme.colors.textSecondary
        // Days of other months, disabled alarms and paused timers
        property color popupOffTextColor: theme.colors.textTertiary
        property color popupHoverColor: theme.colors.hover
        // Days on which an alarm doesn't ring
        property color popupControlColor: theme.colors.control
        property color popupCardColor: theme.colors.card
        property color popupCardBorderColor: theme.colors.cardBorder
        // Background of the selected time
        property color popupChosenColor: theme.colors.selected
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
        property font popupTitleFont
        popupTitleFont.family: theme.popup.font.family
        popupTitleFont.pixelSize: 12
        popupTitleFont.weight: 600
        property font popupTabFont
        popupTabFont.family: theme.popup.font.family
        popupTabFont.pixelSize: 12
        popupTabFont.weight: 600
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
        property int popupIconSize: 12
        // Font of the times on the cards and of the selected time in the picker
        property font timeFont
        timeFont.family: theme.popup.font.family
        timeFont.pixelSize: 20
        timeFont.weight: 600
        timeFont.features: { "tnum": 1 }
        // Font of the other times in the picker
        property font pickerFont
        pickerFont.family: theme.popup.font.family
        pickerFont.pixelSize: 15
        property font weekdayFont
        weekdayFont.family: theme.popup.font.family
        weekdayFont.pixelSize: 11
        property font weekNumberFont
        weekNumberFont.family: theme.popup.font.family
        weekNumberFont.pixelSize: 11
        property color popupDividerColor: theme.colors.divider
    }

    component Glyph: Text {
        textFormat: Text.PlainText
        color: clock.settings.popupSecondaryTextColor
        font.family: clock.settings.popupIconFont.family
        font.weight: clock.settings.popupIconFont.weight
        font.variableAxes: clock.settings.popupIconFont.variableAxes
        font.pixelSize: clock.settings.popupIconSize
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }

    component IconButton: AbstractButton {
        id: iconButton

        property int size: clock.settings.popupIconSize

        implicitWidth: 28
        implicitHeight: 28
        hoverEnabled: true
        contentItem: Glyph {
            text: iconButton.text
            font.pixelSize: iconButton.size
        }
        background: Rectangle {
            radius: 4
            color: iconButton.hovered || iconButton.visualFocus ? clock.settings.popupHoverColor : "transparent"
        }
    }

    component PickerRow: Text {
        id: pickerRow

        property bool chosen
        signal clicked()

        height: 40
        textFormat: Text.PlainText
        font: chosen ? clock.settings.timeFont : clock.settings.pickerFont
        color: chosen ? clock.settings.popupTextColor : clock.settings.popupOffTextColor
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter

        TapHandler {
            onTapped: pickerRow.clicked()
        }
    }

    // A column of the time picker
    component Loop: PathView {
        id: loop

        property string name
        // 1 for a 12-hour clock
        property int first: 0
        readonly property int value: currentIndex + first
        property string typed: ""
        property real scrolled: 0
        signal accepted()

        function show(number: int) {
            highlightMoveDuration = 0
            currentIndex = number - first
            highlightMoveDuration = 150
        }

        function type(digit: string) {
            let text = typed + digit
            if (text.length > 2 || Number(text) >= count + first)
                text = digit
            typed = text
            typing.restart()
            if (Number(text) >= first)
                currentIndex = Number(text) - first
        }

        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: 120
        clip: true
        activeFocusOnTab: true
        pathItemCount: 5
        preferredHighlightBegin: 0.5
        preferredHighlightEnd: 0.5
        highlightRangeMode: PathView.StrictlyEnforceRange
        snapMode: PathView.SnapToItem
        highlightMoveDuration: 150
        Accessible.role: Accessible.SpinBox
        Accessible.name: `${name} ${value}`
        Keys.onUpPressed: decrementCurrentIndex()
        Keys.onDownPressed: incrementCurrentIndex()
        Keys.onReturnPressed: accepted()
        Keys.onPressed: event => {
            if (event.text >= "0" && event.text <= "9") {
                type(event.text)
                event.accepted = true
            }
        }
        onActiveFocusChanged: typed = ""

        path: Path {
            startX: loop.width / 2
            startY: -40

            PathLine {
                x: loop.width / 2
                y: 160
            }
        }

        delegate: PickerRow {
            required property int index

            width: PathView.view?.width ?? 0
            text: String(index + loop.first).padStart(2, "0")
            chosen: PathView.isCurrentItem
            onClicked: {
                loop.forceActiveFocus()
                loop.currentIndex = index
            }
        }

        Timer {
            id: typing

            interval: 1500
            onTriggered: loop.typed = ""
        }

        WheelHandler {
            onWheel: event => {
                loop.scrolled += event.angleDelta.y
                if (Math.abs(loop.scrolled) < 120)
                    return
                if (loop.scrolled > 0)
                    loop.decrementCurrentIndex()
                else
                    loop.incrementCurrentIndex()
                loop.scrolled = 0
            }
        }
    }

    component PickerLine: Rectangle {
        Layout.fillHeight: true
        implicitWidth: 1
        color: clock.settings.popupDividerColor
    }

    component Picker: Item {
        default property alias columns: pickerColumns.data

        Layout.fillWidth: true
        implicitHeight: 120

        Rectangle {
            y: 40
            width: parent.width
            height: 40
            radius: 4
            color: clock.settings.popupChosenColor
        }

        RowLayout {
            id: pickerColumns

            anchors.fill: parent
            spacing: 0
        }
    }

    // The two buttons at the bottom of a page
    component ButtonPair: RowLayout {
        id: pair

        property string main
        property string other
        property bool mainEnabled: true
        signal mainClicked()
        signal otherClicked()

        Layout.fillWidth: true
        spacing: 8

        Button {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            text: pair.main
            highlighted: true
            enabled: pair.mainEnabled
            onClicked: pair.mainClicked()
        }

        Button {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            text: pair.other
            onClicked: pair.otherClicked()
        }
    }

    component DayButton: AbstractButton {
        id: dayButton

        required property string modelData
        required property int index
        readonly property bool chosen: clock.editDays.includes(index)

        text: modelData[0]
        implicitWidth: 32
        implicitHeight: 32
        hoverEnabled: true
        Accessible.role: Accessible.CheckBox
        Accessible.name: modelData
        Accessible.checked: chosen
        onClicked: clock.toggleDay(index)
        contentItem: Text {
            text: dayButton.text
            textFormat: Text.PlainText
            font: clock.settings.popupFont
            color: dayButton.chosen ? clock.settings.todayTextColor : clock.settings.popupSecondaryTextColor
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 16
            color: dayButton.chosen ? clock.settings.accentColor : clock.settings.popupControlColor
            border.width: dayButton.visualFocus ? 2 : 0
            border.color: clock.settings.popupTextColor

            Rectangle {
                anchors.fill: parent
                radius: 16
                visible: dayButton.hovered && !dayButton.chosen
                color: clock.settings.popupHoverColor
            }
        }
    }

    component Card: Rectangle {
        property string time
        property string info
        property bool on: true
        // The left edge of the buttons
        property real textEnd: width

        width: ListView.view?.width ?? 0
        height: 60
        radius: 4
        color: clock.settings.popupCardColor
        border.width: 1
        border.color: clock.settings.popupCardBorderColor

        Text {
            x: 12
            y: 6
            text: parent.time
            textFormat: Text.PlainText
            font: clock.settings.timeFont
            color: parent.on ? clock.settings.popupTextColor : clock.settings.popupOffTextColor
        }

        Text {
            x: 12
            y: 33
            width: parent.textEnd - x - 8
            text: parent.info
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font: clock.settings.popupSmallFont
            color: parent.on ? clock.settings.popupSecondaryTextColor : clock.settings.popupOffTextColor
        }
    }

    // Updates its rows in place, so that the scroll position doesn't change
    component CardList: ListView {
        property var rows: []

        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 4
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: ListModel {
            id: cards
        }
        onRowsChanged: {
            for (let i = 0; i < rows.length; i++)
                cards.set(i, rows[i])
            if (cards.count > rows.length)
                cards.remove(rows.length, cards.count - rows.length)
        }
        ScrollBar.vertical: ScrollBar {}
    }

    component TimerCard: Card {
        id: timerCard

        required property var model
        readonly property bool paused: model.paused > 0
        readonly property int secondsLeft: clock.timerLeft(model)

        time: clock.leftText(secondsLeft)
        info: clock.timerText(model)
        on: !paused
        textEnd: timerButtons.x

        Row {
            id: timerButtons

            anchors.right: parent.right
            anchors.rightMargin: 8
            y: 13
            spacing: 4

            IconButton {
                text: timerCard.paused ? clock.settings.icons.resume : clock.settings.icons.pause
                size: 14
                Accessible.name: timerCard.paused ? "Resume" : "Pause"
                onClicked: {
                    if (timerCard.paused)
                        alarms.resumeTimer(timerCard.model.id)
                    else
                        alarms.pauseTimer(timerCard.model.id)
                }
            }

            IconButton {
                text: clock.settings.icons.cancel
                size: 14
                Accessible.name: "Cancel"
                onClicked: alarms.cancelTimer(timerCard.model.id)
            }
        }

        Rectangle {
            x: 12
            y: 54
            width: parent.width - 24
            height: 2
            radius: 1
            color: clock.settings.popupDividerColor

            Rectangle {
                width: parent.width * timerCard.secondsLeft / timerCard.model.duration
                height: 2
                radius: 1
                color: timerCard.paused ? clock.settings.popupOffTextColor : clock.settings.accentColor
            }
        }
    }

    component AlarmCard: Card {
        id: card

        required property var model

        time: model.time
        info: model.text
        on: model.on
        textEnd: alarmSwitch.x

        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            visible: cardArea.containsMouse
            color: clock.settings.popupHoverColor
        }

        MouseArea {
            id: cardArea

            anchors.fill: parent
            hoverEnabled: true
            Accessible.role: Accessible.Button
            Accessible.name: `Change ${card.model.time} ${card.model.text}`
            Accessible.onPressAction: clock.editAlarm(card.model.id)
            onClicked: clock.editAlarm(card.model.id)
        }

        Switch {
            id: alarmSwitch

            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            leftPadding: 0
            rightPadding: 0
            checked: card.model.on
            Accessible.name: card.model.time
            onToggled: alarms.turnAlarm(card.model.id, checked)
        }
    }

    component CityCard: Card {
        id: cityCard

        required property var model

        time: model.time
        info: model.text
        textEnd: removeButton.x

        HoverHandler {
            id: cityHover
        }

        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            visible: cityHover.hovered
            color: clock.settings.popupHoverColor
        }

        // Marks the city shown on the bar
        Rectangle {
            x: 1
            anchors.verticalCenter: parent.verticalCenter
            width: 3
            height: 16
            radius: 1.5
            visible: cityCard.model.shown
            color: clock.settings.accentColor
        }

        MouseArea {
            anchors.fill: parent
            Accessible.role: Accessible.Button
            Accessible.name: `Show ${cityCard.model.name} on the bar`
            Accessible.onPressAction: clock.showCity(cityCard.model.name)
            onClicked: clock.showCity(cityCard.model.name)
        }

        IconButton {
            id: removeButton

            objectName: "remove"
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            visible: cityCard.model.saved && cityHover.hovered
            text: clock.settings.icons.remove
            size: 14
            Accessible.name: `Delete ${cityCard.model.name}`
            onClicked: zones.removeCity(cityCard.model.name)
        }
    }

    // A city in the search results
    component CityRow: AbstractButton {
        id: cityRow

        required property var modelData

        width: ListView.view?.width ?? 0
        implicitHeight: 32
        leftPadding: 10
        rightPadding: 14
        hoverEnabled: true
        Accessible.name: modelData.name
        onClicked: clock.saveCity(modelData.name)
        contentItem: RowLayout {
            Text {
                Layout.fillWidth: true
                text: cityRow.modelData.name
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font: clock.settings.popupFont
                color: clock.settings.popupTextColor
            }

            Text {
                text: clock.minute ? clock.zoneTime(cityRow.modelData.zone) : ""
                textFormat: Text.PlainText
                font: clock.settings.popupSmallFont
                color: clock.settings.popupSecondaryTextColor
            }
        }
        background: Rectangle {
            radius: 4
            color: cityRow.hovered || cityRow.visualFocus ? clock.settings.popupHoverColor : "transparent"
        }
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: clock.theme
        onLocaleChanged: clock.refresh()
    }

    property bool showAlternate: false
    // The selected city if this clock has its own timeZones. All other clocks share zones.shownCity.
    property string ownCity: ""

    readonly property string activeFormat: showAlternate ? settings.alternateFormat : settings.format
    readonly property var shownCity: {
        const name = settings.timeZones.length > 0 ? ownCity : zones.shownCity
        return cities.find(city => city.name === name) ?? cities[0]
    }
    readonly property string timeZone: shownCity.zone
    readonly property bool dark: theme.dark
    readonly property string edge: bar.edge
    readonly property bool sideways: edge === "left" || edge === "right"

    readonly property list<string> dayNames: ["Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"]
    readonly property bool twelveHours: /ap/i.test(settings.alarmFormat)
    readonly property bool rings: Boolean(alarms.ringing)
    // The timer shown on the bar
    readonly property var nextTimer: alarms.timers[0] ?? null
    // Changes at midnight to update "Today" and "Tomorrow"
    property string date: ""
    // Changes every minute to update the time of the cities
    property int minute: 0

    // {id, time, text, on}
    readonly property var alarmCards: date && alarms.alarms.map(alarm => ({ id: alarm.id,
        time: timeText(new Date(2000, 0, 1, alarm.hour, alarm.minute)), text: alarmText(alarm), on: alarm.on }))

    // {name, zone, saved}. saved is true for cities that were added in the popup.
    readonly property var cities: {
        const own = (settings.timeZones.length > 0 ? settings.timeZones : [""]).map(zone => ({
            name: isLocal(zone) ? "Local time" : zone.split("/").pop().replace(/_/g, " "), zone: zone, saved: false }))
        return own.concat(zones.cities.filter(city => !own.some(other => other.name === city.name))
            .map(city => ({ name: city.name, zone: city.zone, saved: true })))
    }
    // {name, time, text, saved, shown}
    readonly property var cityCards: minute && cities.map(city => ({ name: city.name, time: zoneTime(city.zone),
        text: cityText(city), saved: city.saved, shown: city.name === shownCity.name }))

    // The open editor: "alarm", "timer", "city" or empty. An editId of 0 creates a new alarm.
    property string editor: ""
    property int editId: 0
    property var editDays: []

    function nextTick(): int {
        const time = new Date()
        if (activeFormat.includes("s"))
            return 1000 - time.getMilliseconds()
        return 60000 - time.getSeconds() * 1000 - time.getMilliseconds()
    }

    function refresh() {
        text = zones.format(timeZone, activeFormat, settings.locale)
        date = new Date().toDateString()
        minute = Math.floor(Date.now() / 60000)
        tick.interval = nextTick()
        tick.restart()
    }

    function toggleFormat() {
        showAlternate = !showAlternate
    }

    function nextTimeZone() {
        if (cities.length > 1)
            showCity(cities[(cities.indexOf(shownCity) + 1) % cities.length].name)
    }

    function toggleCalendar() {
        if (calendar.visible) {
            calendar.close()
            return
        }
        // The window that shows the ringing alarm has been created
        if (rings)
            return
        const [year, month, day] = zones.format(timeZone, "yyyy-M-d", "C").split("-").map(Number)
        calendar.today = new Date(year, month - 1, day)
        calendar.month = calendar.today.getMonth()
        calendar.year = calendar.today.getFullYear()
        tabs.currentIndex = 0
        editor = ""
        // The window may still be fading out from the last alarm
        ringWindow.hide()
        placePopup()
        calendar.open()
    }

    function placePopup() {
        calendar.place(clock, edge, settings.popupGap, "center")
    }

    function timeText(at: var): string {
        return Qt.formatTime(new Date(at), settings.alarmFormat)
    }

    function daysText(days: var): string {
        switch (days.join("")) {
        case "0123456":
            return "Every day"
        case "01234":
            return "Monday to Friday"
        case "56":
            return "Saturday and Sunday"
        }
        return days.length === 1 ? `Every ${dayNames[days[0]]}` : days.map(day => dayNames[day].slice(0, 3)).join(", ")
    }

    // The text for alarms without repeat
    function onceText(hour: int, minute: int): string {
        const now = new Date()
        return hour * 60 + minute > now.getHours() * 60 + now.getMinutes() ? "Today" : "Tomorrow"
    }

    function alarmText(alarm: var): string {
        const text = alarm.snoozedUntil ? `Snoozed until ${timeText(alarm.snoozedUntil)}`
            : alarm.days.length > 0 ? daysText(alarm.days) : alarm.on ? onceText(alarm.hour, alarm.minute) : "Once"
        return alarm.name ? `${alarm.name}, ${text.replace(/^(Snoozed|Every|Today|Tomorrow|Once)/, word => word.toLowerCase())}` : text
    }

    function ringTitle(ring: var): string {
        return ring.name || (ring.kind === "timer" ? "Time's up" : timeText(ring.at))
    }

    function ringText(ring: var): string {
        if (ring.kind === "alarm")
            return ring.name ? timeText(ring.at) : ""
        return durationText(ring.duration)
    }

    function durationText(seconds: int): string {
        const parts = [[Math.floor(seconds / 3600), "h"], [Math.floor(seconds / 60) % 60, "min"], [seconds % 60, "s"]]
        return parts.filter(part => part[0] > 0).map(part => part.join(" ")).join(" ")
    }

    function zoneTime(zone: string): string {
        return zones.format(zone, settings.alarmFormat, settings.locale)
    }

    function isLocal(zone: string): bool {
        return zone === "" || zone === "local"
    }

    function cityText(city: var): string {
        if (isLocal(city.zone))
            return city.name
        const minutes = zones.minutesAhead(city.zone)
        const [day, today] = [city.zone, ""].map(zone => zones.format(zone, "yyyyMMdd", "C"))
        return [
            city.name,
            day > today ? "tomorrow" : day < today ? "yesterday" : "",
            minutes === 0 ? "same time" : `${durationText(Math.abs(minutes) * 60)} ${minutes > 0 ? "ahead" : "behind"}`
        ].filter(part => part).join(", ")
    }

    function leftText(seconds: int): string {
        const hours = Math.floor(seconds / 3600)
        const text = [Math.floor(seconds / 60) % 60, seconds % 60].map(part => String(part).padStart(2, "0")).join(":")
        return hours > 0 ? `${hours}:${text}` : text
    }

    function addAlarm() {
        openEditor(0, (new Date().getHours() + 1) % 24, 0, [], "")
    }

    function editAlarm(id: int) {
        const alarm = alarms.alarms.find(item => item.id === id)
        openEditor(id, alarm.hour, alarm.minute, alarm.days, alarm.name)
    }

    function openEditor(id: int, hour: int, minute: int, days: var, name: string) {
        editId = id
        editDays = days
        nameField.text = name
        hourLoop.show(twelveHours ? hour % 12 || 12 : hour)
        minuteLoop.show(minute)
        halfList.currentIndex = hour < 12 ? 0 : 1
        editor = "alarm"
        hourLoop.forceActiveFocus()
    }

    function editHour(): int {
        return twelveHours ? hourLoop.value % 12 + halfList.currentIndex * 12 : hourLoop.value
    }

    function saveAlarm() {
        alarms.saveAlarm(editId, editHour(), minuteLoop.value, editDays, nameField.text.trim())
        editor = ""
    }

    function toggleDay(day: int) {
        editDays = editDays.includes(day) ? editDays.filter(other => other !== day) : editDays.concat([day]).sort()
    }

    function timerLeft(timer: var): int {
        return timer.paused || Math.max(0, Math.ceil((timer.endsAt - alarms.now) / 1000))
    }

    function timerText(timer: var): string {
        const text = timer.paused ? "Paused" : `Rings at ${timeText(timer.endsAt)}`
        return timer.name ? `${timer.name}, ${text[0].toLowerCase()}${text.slice(1)}` : text
    }

    function addTimer() {
        timerName.text = ""
        timerHours.show(0)
        timerMinutes.show(5)
        timerSeconds.show(0)
        editor = "timer"
        timerMinutes.forceActiveFocus()
    }

    function startTimer() {
        const seconds = timerHours.value * 3600 + timerMinutes.value * 60 + timerSeconds.value
        if (seconds === 0)
            return
        alarms.runTimer(seconds, timerName.text.trim())
        editor = ""
    }

    function addCity() {
        cityField.text = ""
        editor = "city"
        cityField.forceActiveFocus()
    }

    function showCity(name: string) {
        if (settings.timeZones.length > 0)
            ownCity = name
        else
            zones.showCity(name)
    }

    function saveCity(name: string) {
        zones.addCity(name)
        editor = ""
    }

    // Uses the text color of the theme and the font of the bar, with the properties from settings.font
    color: clock.settings.popupTextColor
    font: clock.settings.font
    verticalAlignment: Text.AlignVCenter
    horizontalAlignment: sideways ? Text.AlignHCenter : Text.AlignLeft
    wrapMode: sideways ? Text.WordWrap : Text.NoWrap
    // Space for the timer
    rightPadding: timeLeft.visible && !sideways ? timeLeft.width + 10 : 0
    bottomPadding: timeLeft.visible && sideways ? timeLeft.height + 4 : 0

    Component.onCompleted: refresh()
    onActiveFormatChanged: refresh()
    onTimeZoneChanged: refresh()
    onRingsChanged: {
        if (!rings)
            ringWindow.leave()
        else if (calendar.visible)
            calendar.close()
        else
            ringWindow.appear()
    }
    Component.onDestruction: {
        calendar.hide()
        ringWindow.hide()
    }

    TimeZones {
        id: zones
    }

    AlarmClock {
        id: alarms

        soundFile: clock.settings.soundFile.toString()
        soundSeconds: clock.settings.sound ? clock.settings.soundSeconds : 0
        soundInterval: clock.settings.soundInterval
    }

    Timer {
        id: tick

        onTriggered: clock.refresh()
    }

    Connections {
        target: clock.Window.window
        function onVisibleChanged() {
            if (!clock.Window.window?.visible)
                calendar.hide()
        }
        function onXChanged() { if (calendar.visible) clock.placePopup() }
        function onYChanged() { if (calendar.visible) clock.placePopup() }
    }

    Grid {
        id: timeLeft

        x: clock.sideways ? (clock.width - width) / 2 : clock.contentWidth + 10
        y: clock.sideways ? (clock.height - height + clock.contentHeight + 4) / 2 : (clock.height - height) / 2
        visible: clock.nextTimer !== null && clock.settings.showTimeLeft
        columns: clock.sideways ? 1 : 2
        spacing: clock.sideways ? 0 : 5
        horizontalItemAlignment: Grid.AlignHCenter
        verticalItemAlignment: Grid.AlignVCenter
        opacity: clock.nextTimer?.paused ? 0.6 : 1

        Text {
            text: clock.settings.icons.timer
            textFormat: Text.PlainText
            color: clock.color
            font.family: clock.settings.iconFont.family
            font.weight: clock.settings.iconFont.weight
            font.variableAxes: clock.settings.iconFont.variableAxes
            font.pixelSize: clock.settings.iconSize
        }

        Text {
            text: clock.nextTimer ? clock.leftText(clock.timerLeft(clock.nextTimer)) : ""
            textFormat: Text.PlainText
            color: clock.color
            font: clock.font
        }
    }

    MouseArea {
        id: mouseArea

        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
        onClicked: mouse => {
            if (mouse.button === Qt.LeftButton)
                clock.toggleCalendar()
            else if (mouse.button === Qt.MiddleButton)
                clock.nextTimeZone()
            else
                clock.toggleFormat()
        }
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: clock.settings.tooltip && mouseArea.containsMouse && !clock.isLocal(clock.timeZone) && !calendar.visible && !clock.rings
        delay: 400
        text: clock.minute ? clock.cityText(clock.shownCity) : ""
        x: clock.edge === "left" ? clock.width + 6 : clock.edge === "right" ? -implicitWidth - 6 : (clock.width - implicitWidth) / 2
        y: clock.sideways ? (clock.height - implicitHeight) / 2 : clock.edge === "bottom" ? -implicitHeight - 6 : clock.height + 6
    }

    PopupWindow {
        id: ringWindow

        property real reveal: 0
        // Keep the data while the window closes
        property var ring: ({ kind: "alarm", name: "", at: 0 })

        function appear() {
            ring = alarms.ringing
            placeRing()
            ringFade.to = 1
            ringFade.restart()
            show()
        }

        function placeRing() {
            place(clock, clock.edge, clock.settings.popupGap, "center")
        }

        function leave() {
            ringFade.to = 0
            ringFade.restart()
        }

        objectName: "ringing"
        title: ring.kind === "timer" ? "Timer" : "Alarm"
        width: clock.settings.popupWidth
        height: ringContent.implicitHeight + 32
        // This window never takes the focus, because the user could be typing
        flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.NoDropShadowWindowHint
            | Qt.WindowDoesNotAcceptFocus
        onHeightChanged: if (visible) placeRing()

        NumberAnimation {
            id: ringFade

            target: ringWindow
            property: "reveal"
            duration: to === 1 ? clock.settings.popupOpenDuration : clock.settings.popupCloseDuration
            easing.type: to === 1 ? Easing.OutCubic : Easing.InCubic
            onFinished: {
                if (to === 0)
                    ringWindow.hide()
            }
        }

        Connections {
            target: alarms
            function onRingingChanged() {
                if (clock.rings)
                    ringWindow.ring = alarms.ringing
            }
        }

        Backdrop {
            bar: ringWindow.visible ? clock.Window.window : null
            item: ringSurface
        }

        Rectangle {
            id: ringSurface

            anchors.fill: parent
            radius: clock.settings.popupRadius
            color: clock.settings.popupColor
            border.width: 1
            border.color: clock.settings.popupBorderColor
            opacity: ringWindow.reveal
            scale: 0.85 + ringWindow.reveal * 0.15
            transformOrigin: clock.edge === "bottom" ? Item.Bottom : clock.edge === "left" ? Item.Left
                : clock.edge === "right" ? Item.Right : Item.Top
            palette.active.accent: clock.settings.accentColor
            palette.inactive.accent: clock.settings.accentColor

            Control {
                x: 16
                y: 16
                width: parent.width - 32
                font: clock.settings.popupFont
                contentItem: ColumnLayout {
                    id: ringContent

                    spacing: 0

                    Row {
                        spacing: 8

                        Glyph {
                            anchors.verticalCenter: parent.verticalCenter
                            text: ringWindow.ring.kind === "timer" ? clock.settings.icons.timer : clock.settings.icons.alarm
                            font.pixelSize: 14
                        }

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: ringWindow.title
                            textFormat: Text.PlainText
                            font: clock.settings.popupSmallFont
                            color: clock.settings.popupSecondaryTextColor
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.topMargin: 8
                        objectName: "ringTitle"
                        text: clock.ringTitle(ringWindow.ring)
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                        font: clock.settings.popupTitleFont
                        color: clock.settings.popupTextColor
                    }

                    Text {
                        visible: text !== ""
                        objectName: "ringText"
                        text: clock.ringText(ringWindow.ring)
                        textFormat: Text.PlainText
                        font: clock.settings.popupFont
                        color: clock.settings.popupSecondaryTextColor
                    }

                    ButtonPair {
                        Layout.topMargin: 12
                        main: "Stop"
                        other: `Snooze ${clock.settings.snoozeMinutes} min`
                        onMainClicked: alarms.stop()
                        onOtherClicked: alarms.snooze(clock.settings.snoozeMinutes)
                    }
                }
            }
        }
    }

    BackdropPopup {
        id: calendar

        property real reveal: 0
        property date today: new Date()
        property int month: today.getMonth()
        property int year: today.getFullYear()

        readonly property var locale: clock.settings.locale ? Qt.locale(clock.settings.locale) : Qt.locale()

        function showMonth(offset: int) {
            const shown = new Date(year, month + offset, 1)
            month = shown.getMonth()
            year = shown.getFullYear()
        }

        objectName: "calendar"
        title: "Calendar"
        width: clock.settings.popupWidth
        height: clock.settings.popupHeight - (clock.settings.showAlarms ? 0 : 45)
        anchor: clock
        font: clock.settings.popupFont
        theme: clock.theme
        backdropItem: surface
        enter: NumberAnimation { target: calendar; property: "reveal"; to: 1; duration: clock.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: calendar; property: "reveal"; to: 0; duration: clock.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (visible)
                return
            reveal = 0
            // This was waiting until the popup was closed
            if (clock.rings)
                ringWindow.appear()
        }

        Rectangle {
            id: surface

            anchors.fill: parent
            radius: clock.settings.popupRadius
            color: clock.settings.popupColor
            palette.active.accent: clock.settings.accentColor
            palette.inactive.accent: clock.settings.accentColor
            border.width: 1
            border.color: clock.settings.popupBorderColor
            opacity: calendar.reveal
            scale: 0.85 + calendar.reveal * 0.15
            transformOrigin: clock.edge === "bottom" ? Item.Bottom : clock.edge === "left" ? Item.Left
                : clock.edge === "right" ? Item.Right : Item.Top

            TabBar {
                id: tabs

                objectName: "tabs"
                x: 8
                y: 1
                width: parent.width - 16
                visible: clock.settings.showAlarms
                background: null

                Repeater {
                    model: ["Calendar", "Alarms", "Timer", "Cities"]

                    delegate: TabButton {
                        required property string modelData

                        text: modelData
                        font: clock.settings.popupTabFont
                        leftPadding: 8
                        rightPadding: 8
                        onClicked: clock.editor = ""
                    }
                }
            }

            Rectangle {
                x: 1
                y: 44
                width: parent.width - 2
                height: 1
                visible: tabs.visible
                color: clock.settings.popupDividerColor
            }

            // Calendar page
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 16
                anchors.topMargin: clock.settings.showAlarms ? 57 : 12
                visible: clock.editor === "" && tabs.currentIndex === 0
                spacing: 8

                RowLayout {
                    spacing: 0

                    Text {
                        objectName: "title"
                        Layout.fillWidth: true
                        text: `${calendar.locale.standaloneMonthName(calendar.month)} ${calendar.year}`
                        textFormat: Text.PlainText
                        font: clock.settings.popupTitleFont
                        color: clock.settings.popupTextColor
                    }

                    IconButton {
                        text: clock.settings.icons.previous
                        Accessible.name: "Previous month"
                        onClicked: calendar.showMonth(-1)
                    }

                    IconButton {
                        text: clock.settings.icons.next
                        Accessible.name: "Next month"
                        onClicked: calendar.showMonth(1)
                    }
                }

                GridLayout {
                    columns: clock.settings.showWeekNumbers ? 2 : 1
                    columnSpacing: 4
                    rowSpacing: 4

                    Item {
                        visible: clock.settings.showWeekNumbers
                    }

                    DayOfWeekRow {
                        Layout.fillWidth: true
                        locale: calendar.locale

                        delegate: Text {
                            required property string shortName

                            text: shortName
                            color: clock.settings.popupOffTextColor
                            font: clock.settings.weekdayFont
                            horizontalAlignment: Text.AlignHCenter
                        }
                    }

                    WeekNumberColumn {
                        visible: clock.settings.showWeekNumbers
                        Layout.fillHeight: true
                        month: calendar.month
                        year: calendar.year
                        locale: calendar.locale

                        delegate: Text {
                            required property int weekNumber

                            text: weekNumber
                            color: clock.settings.popupOffTextColor
                            font: clock.settings.weekNumberFont
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }

                    MonthGrid {
                        id: grid

                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        month: calendar.month
                        year: calendar.year
                        locale: calendar.locale

                        delegate: Text {
                            id: day

                            required property var model
                            readonly property bool today: model.date.toDateString() === calendar.today.toDateString()

                            text: model.day
                            color: today ? clock.settings.todayTextColor
                                : model.month === grid.month ? clock.settings.popupTextColor : clock.settings.popupOffTextColor
                            font: clock.settings.popupSmallFont
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter

                            Rectangle {
                                anchors.centerIn: parent
                                width: 28
                                height: 28
                                radius: 14
                                color: clock.settings.accentColor
                                visible: day.today
                                z: -1
                            }
                        }
                    }
                }
            }

            // Alarms page
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 16
                anchors.topMargin: 59
                visible: clock.editor === "" && tabs.currentIndex === 1
                spacing: 12

                CardList {
                    objectName: "alarms"
                    rows: clock.alarmCards
                    delegate: AlarmCard {}

                    Text {
                        anchors.centerIn: parent
                        visible: parent.count === 0
                        text: "No alarms yet"
                        textFormat: Text.PlainText
                        font: clock.settings.popupFont
                        color: clock.settings.popupSecondaryTextColor
                    }
                }

                Button {
                    Layout.fillWidth: true
                    text: "Add alarm"
                    highlighted: true
                    onClicked: clock.addAlarm()
                }
            }

            // Alarm editor
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 16
                anchors.topMargin: 57
                visible: clock.editor === "alarm"
                spacing: 0

                Picker {
                    Loop {
                        id: hourLoop

                        name: "Hour"
                        model: clock.twelveHours ? 12 : 24
                        first: clock.twelveHours ? 1 : 0
                        onAccepted: clock.saveAlarm()
                    }

                    PickerLine {}

                    Loop {
                        id: minuteLoop

                        objectName: "minutes"
                        name: "Minute"
                        model: 60
                        onAccepted: clock.saveAlarm()
                    }

                    PickerLine {
                        visible: clock.twelveHours
                    }

                    ListView {
                        id: halfList

                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.fillHeight: true
                        visible: clock.twelveHours
                        clip: true
                        activeFocusOnTab: true
                        boundsBehavior: Flickable.StopAtBounds
                        preferredHighlightBegin: 40
                        preferredHighlightEnd: 80
                        highlightRangeMode: ListView.StrictlyEnforceRange
                        snapMode: ListView.SnapToItem
                        highlightMoveDuration: 150
                        model: ["AM", "PM"]
                        Keys.onReturnPressed: clock.saveAlarm()

                        delegate: PickerRow {
                            required property string modelData
                            required property int index

                            width: ListView.view.width
                            text: modelData
                            chosen: ListView.isCurrentItem
                            onClicked: halfList.currentIndex = index
                        }
                    }
                }

                Row {
                    Layout.fillWidth: true
                    Layout.topMargin: 12
                    spacing: (width - 7 * 32) / 6

                    Repeater {
                        model: clock.dayNames

                        delegate: DayButton {}
                    }
                }

                Text {
                    Layout.topMargin: 6
                    text: clock.editDays.length > 0 ? clock.daysText(clock.editDays)
                        : `Once, ${clock.onceText(clock.editHour(), minuteLoop.value).toLowerCase()}`
                    textFormat: Text.PlainText
                    font: clock.settings.popupSmallFont
                    color: clock.settings.popupSecondaryTextColor
                }

                RowLayout {
                    Layout.topMargin: 10
                    spacing: 8

                    TextField {
                        id: nameField

                        ContextMenu.menu: null
                        Layout.fillWidth: true
                        placeholderText: "Name"
                        maximumLength: 100
                        onAccepted: clock.saveAlarm()
                    }

                    IconButton {
                        visible: clock.editId > 0
                        text: clock.settings.icons.remove
                        size: 14
                        Accessible.name: "Delete the alarm"
                        onClicked: {
                            alarms.removeAlarm(clock.editId)
                            clock.editor = ""
                        }
                    }
                }

                Item {
                    Layout.fillHeight: true
                }

                ButtonPair {
                    main: "Save"
                    other: "Cancel"
                    onMainClicked: clock.saveAlarm()
                    onOtherClicked: clock.editor = ""
                }
            }

            // Timers page
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 16
                anchors.topMargin: 59
                visible: clock.editor === "" && tabs.currentIndex === 2
                spacing: 8

                CardList {
                    rows: alarms.timers
                    delegate: TimerCard {}

                    Text {
                        anchors.centerIn: parent
                        visible: parent.count === 0
                        text: "No timers yet"
                        textFormat: Text.PlainText
                        font: clock.settings.popupFont
                        color: clock.settings.popupSecondaryTextColor
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Repeater {
                        model: clock.settings.timerMinutes

                        delegate: Button {
                            required property int modelData

                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            leftPadding: 0
                            rightPadding: 0
                            text: `${modelData} min`
                            font: clock.settings.popupSmallFont
                            onClicked: alarms.runTimer(modelData * 60, "")
                        }
                    }
                }

                Button {
                    Layout.fillWidth: true
                    Layout.topMargin: 3
                    text: "Add timer"
                    highlighted: true
                    onClicked: clock.addTimer()
                }
            }

            // Timer editor
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 16
                anchors.topMargin: 57
                visible: clock.editor === "timer"
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    Repeater {
                        model: ["Hours", "Minutes", "Seconds"]

                        delegate: Text {
                            required property string modelData

                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            text: modelData
                            textFormat: Text.PlainText
                            horizontalAlignment: Text.AlignHCenter
                            font: clock.settings.popupSmallFont
                            color: clock.settings.popupSecondaryTextColor
                        }
                    }
                }

                Picker {
                    Layout.topMargin: 8

                    Loop {
                        id: timerHours

                        name: "Hours"
                        model: 24
                        onAccepted: clock.startTimer()
                    }

                    PickerLine {}

                    Loop {
                        id: timerMinutes

                        name: "Minutes"
                        model: 60
                        onAccepted: clock.startTimer()
                    }

                    PickerLine {}

                    Loop {
                        id: timerSeconds

                        name: "Seconds"
                        model: 60
                        onAccepted: clock.startTimer()
                    }
                }

                Item {
                    Layout.fillHeight: true
                }

                TextField {
                    id: timerName

                    ContextMenu.menu: null
                    Layout.fillWidth: true
                    Layout.bottomMargin: 26
                    placeholderText: "Name"
                    maximumLength: 100
                    onAccepted: clock.startTimer()
                }

                ButtonPair {
                    main: "Start"
                    mainEnabled: timerHours.value + timerMinutes.value + timerSeconds.value > 0
                    other: "Cancel"
                    onMainClicked: clock.startTimer()
                    onOtherClicked: clock.editor = ""
                }
            }

            // Cities page
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 16
                anchors.topMargin: 59
                visible: clock.editor === "" && tabs.currentIndex === 3
                spacing: 12

                CardList {
                    objectName: "cities"
                    rows: clock.cityCards
                    delegate: CityCard {}
                }

                Button {
                    objectName: "addCity"
                    Layout.fillWidth: true
                    text: "Add city"
                    highlighted: true
                    onClicked: clock.addCity()
                }
            }

            // City search
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 16
                anchors.topMargin: 59
                visible: clock.editor === "city"
                spacing: 8

                TextField {
                    id: cityField

                    objectName: "search"
                    ContextMenu.menu: null
                    Layout.fillWidth: true
                    placeholderText: "Search city"
                    onAccepted: {
                        if (text.trim() !== "" && cityList.count > 0)
                            clock.saveCity(cityList.model[0].name)
                    }
                }

                ListView {
                    id: cityList

                    objectName: "found"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: zones.findCities(cityField.text)
                    delegate: CityRow {}
                    ScrollBar.vertical: ScrollBar {}

                    Text {
                        anchors.centerIn: parent
                        visible: parent.count === 0
                        text: "No city found"
                        textFormat: Text.PlainText
                        font: clock.settings.popupFont
                        color: clock.settings.popupSecondaryTextColor
                    }
                }

                Button {
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    text: "Cancel"
                    onClicked: clock.editor = ""
                }
            }
        }
    }
}
