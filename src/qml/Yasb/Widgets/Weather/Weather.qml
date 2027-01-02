pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl
import QtQuick.Layouts
import QtQuick.Shapes
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: weather

    component PopupIcons: QtObject {
        property string refresh
    }

    component Settings: QtObject {
        required property Theme theme

        // Widgets with the same ID use the same location. Set a different ID to show another location.
        property string locationId: "weather"
        // metric or imperial
        property string units: "metric"
        // Number of days in the popup, 1 to 14
        property int forecastDays: 7
        // How often to load the forecast, in milliseconds (60000 to 86400000)
        property int updateInterval: 3600000
        // Round temperatures to whole degrees
        property bool hideDecimal: false
        // 24h or 12h
        property string timeFormat: "24h"
        // Placeholders: {temp}, {feelslike}, {min_temp}, {max_temp}, {humidity}, {pressure}, {precipitation},
        // {precipitation_probability}, {rain_chance}, {snow_chance}, {wind}, {wind_dir}, {cloud}, {uv}, {location},
        // {condition_text}, {is_day}, {sunrise} and {sunset}. Leave it empty to show only the icon.
        property string label: "{temp}"
        property string alternateLabel: "{location}: Min {min_temp}, Max {max_temp}"
        property string noLocationLabel: qsTr("Set location")
        // Show the location, the weather and today's temperatures in a tooltip
        property bool tooltip: true
        // Show the picture or icon before the label
        property bool showIcon: true
        property int iconSize: 18
        // Custom pictures for each condition, for example ({ sunnyDay: "sun.png", default: "sky.svg" }). All others use
        // the default pictures. Conditions: sunnyDay, clearNight, cloudyDay, cloudyNight, foggyDay, foggyNight,
        // drizzleDay, drizzleNight, rainyDay, rainyNight, snowyDay, snowyNight, thunderstormDay, thunderstormNight and
        // default.
        property var pictures: ({})
        // Icons from iconFont that are shown on the bar instead of the pictures. The names are the same as for
        // pictures, for example ({ sunnyDay: "\ue30d", clearNight: "\ue32b", rainyDay: "\ue308", default: "\ue30d" }).
        property var glyphs: ({})
        // A hotkey that opens the popup, for example "alt+shift+w"
        property string hotkey: ""
        property int popupWidth: 424
        // Alignment of the popup with the widget: left, center or right. On a vertical bar: top, center or bottom.
        property string popupAlignment: "center"
        property bool showHourly: true
        // Minimum width of an hour. The hours are resized to fill the popup.
        property int hourWidth: 54
        // If the list of days is higher than this, it can be scrolled
        property int maxListHeight: 320
        // Colors of the temperature bars, from the coldest to the warmest day. The hourly graph uses the cold color.
        property color coldColor: theme.dark ? "#2F7CF6" : "#0B3F9E"
        property color warmColor: theme.dark ? "#8BE0FF" : "#3AA0F0"
        // Colors for the chance of rain and snow
        property color rainColor: theme.colors.textTertiary
        property color errorColor: theme.colors.critical
        // Text on the bar. By default it uses the color of the theme and the font of the bar. Properties set in font
        // override the bar's font.
        property color textColor: theme.colors.text
        property font font
        // Icons use the icon font of the theme. Properties set here override it.
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
        // Marks the current temperature on the bar of today
        property color markerColor: theme.dark ? "#202020" : "#F3F3F3"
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
        readonly property PopupIcons popupIcons: PopupIcons {
            refresh: "\ue72c"
        }
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
        // Size of the icons in the popup, for example the refresh button
        property int popupIconSize: 14
        property int popupOpenDuration: theme.popup.openDuration
        property int popupCloseDuration: theme.popup.closeDuration
        // The context menu of the search field. Defaults to the theme.
        property int menuWidth: 200
        property color menuColor: theme.menu.background
        property color menuBorderColor: theme.menu.border
        property color menuTextColor: theme.colors.text
        property real menuRadius: theme.menu.radius
        property font menuFont: theme.menu.font
        // Duration of the menu's fade-in animation in milliseconds
        property int menuOpenDuration: theme.menu.openDuration
        // Icon size in the context menu of text fields
        property int menuIconSize: 16
        property color popupSecondaryBackgroundColor: theme.colors.backgroundSecondary
        property color popupCardColor: theme.colors.card
        property color popupCardBorderColor: theme.colors.cardBorder
        property color popupDividerColor: theme.colors.divider
        property color popupTertiaryTextColor: theme.colors.textTertiary
        property color popupHoverColor: theme.colors.hover
        property color popupSelectedColor: theme.colors.selected
        property font popupTitleFont
        popupTitleFont.family: theme.popup.font.family
        popupTitleFont.pixelSize: 16
        popupTitleFont.weight: 600
        // Fonts for the current temperature, the condition, the days and hourly values, the readings, and the times of
        // the hours
        property font temperatureFont
        temperatureFont.family: theme.popup.font.family
        temperatureFont.pixelSize: 48
        temperatureFont.weight: 300
        property font forecastFont
        forecastFont.family: theme.popup.font.family
        forecastFont.pixelSize: 14
        property font readingFont
        readingFont.family: theme.popup.font.family
        readingFont.pixelSize: 14
        readingFont.weight: 600
        property font hourFont
        hourFont.family: theme.popup.font.family
        hourFont.pixelSize: 12
        property font nowFont
        nowFont.family: theme.popup.font.family
        nowFont.pixelSize: 12
        nowFont.weight: 600
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: weather.theme
    }

    property bool showAlternate: false

    readonly property bool dark: theme.dark
    readonly property string edge: bar.edge
    // The default pictures, used if settings.pictures has none for a condition
    readonly property var builtinPictures: ({
        sunnyDay: Qt.resolvedUrl("icons/sunny-day.svg"),
        clearNight: Qt.resolvedUrl("icons/clear-night.svg"),
        cloudyDay: Qt.resolvedUrl("icons/cloudy-day.svg"),
        cloudyNight: Qt.resolvedUrl("icons/cloudy-night.svg"),
        foggyDay: Qt.resolvedUrl("icons/foggy.svg"),
        foggyNight: Qt.resolvedUrl("icons/foggy.svg"),
        drizzleDay: Qt.resolvedUrl("icons/drizzle.svg"),
        drizzleNight: Qt.resolvedUrl("icons/drizzle.svg"),
        rainyDay: Qt.resolvedUrl("icons/rainy-day.svg"),
        rainyNight: Qt.resolvedUrl("icons/rainy-night.svg"),
        snowyDay: Qt.resolvedUrl("icons/snowy.svg"),
        snowyNight: Qt.resolvedUrl("icons/snowy.svg"),
        thunderstormDay: Qt.resolvedUrl("icons/thunderstorm.svg"),
        thunderstormNight: Qt.resolvedUrl("icons/thunderstorm.svg"),
        default: Qt.resolvedUrl("icons/sunny-day.svg")
    })

    readonly property var values: forecast.values
    readonly property string glyph: settings.glyphs[forecast.condition] ?? settings.glyphs["default"] ?? ""
    readonly property string text: forecast.hasLocation ? format(showAlternate ? settings.alternateLabel : settings.label) : settings.noLocationLabel
    // When the forecast was loaded. If it wasn't today, the date is included.
    readonly property string updated: {
        const at = forecast.updated
        if (!(at instanceof Date) || isNaN(at))
            return ""
        const time = Qt.formatTime(at, settings.timeFormat === "12h" ? "h:mm AP" : "HH:mm")
        return at.toDateString() === new Date().toDateString() ? time
            : `${Qt.locale().dayName(at.getDay(), Locale.ShortFormat)} ${time}`
    }

    function format(template: string): string {
        return template.replace(/\{(\w+)\}/g, (match, key) => weather.values[key] ?? match)
    }

    // Formats a chance of rain or snow. Empty if Open-Meteo has no value.
    function chance(value: var): string {
        return Number.isFinite(value) ? `${Math.round(value)}%` : ""
    }

    // Formats a temperature without its unit, for example 12° or 12.4°
    function degrees(value: var): string {
        return Number.isFinite(value) ? `${settings.hideDecimal ? Math.round(value) : value}°` : "--"
    }

    // Formats a temperature as whole degrees, for example 12°. Used for the hours and days.
    function whole(value: var): string {
        return Number.isFinite(value) ? `${Math.round(value)}°` : "--"
    }

    function picture(condition: string): url {
        return settings.pictures[condition] ?? builtinPictures[condition] ?? settings.pictures["default"]
            ?? builtinPictures["default"]
    }

    function dayName(index: int, weekday: int, format: int): string {
        return index === 0 ? qsTr("Today") : Qt.locale().dayName(weekday, format)
    }

    // Returns an SVG path with a smooth curve that stays between the values of the points
    function spline(points: var): string {
        if (points.length < 2)
            return ""
        let path = `M ${points[0].x} ${points[0].y}`
        const last = points.length - 1
        for (let index = 0; index < last; ++index) {
            const p0 = points[Math.max(0, index - 1)]
            const p1 = points[index]
            const p2 = points[index + 1]
            const p3 = points[Math.min(last, index + 2)]
            const low = Math.min(p1.y, p2.y)
            const high = Math.max(p1.y, p2.y)
            const y1 = Math.max(low, Math.min(p1.y + (p2.y - p0.y) * 0.2, high))
            const y2 = Math.max(low, Math.min(p2.y - (p3.y - p1.y) * 0.2, high))
            path += ` C ${p1.x + (p2.x - p0.x) * 0.2} ${y1} ${p2.x - (p3.x - p1.x) * 0.2} ${y2} ${p2.x} ${p2.y}`
        }
        return path
    }

    // Returns a color between coldColor (0) and warmColor (1) by interpolating the hue
    function warmth(position: real): color {
        const mix = (from, to) => from + (to - from) * position
        return Qt.hsla(mix(settings.coldColor.hslHue, settings.warmColor.hslHue), mix(settings.coldColor.hslSaturation, settings.warmColor.hslSaturation),
            mix(settings.coldColor.hslLightness, settings.warmColor.hslLightness), 1)
    }

    function placePopup() {
        popup.place(weather, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
            return
        }
        popup.day = 0
        popup.choosing = false
        hourlyFlick.contentX = 0
        dayList.contentY = 0
        placePopup()
        popup.open()
        if (popup.picking)
            chooseLocation()
    }

    function chooseLocation() {
        popup.choosing = true
        field.text = ""
        Qt.callLater(() => field.forceActiveFocus())
    }

    function pick(place: var) {
        forecast.setLocation(place)
        popup.choosing = false
        popup.day = 0
    }

    implicitWidth: row.implicitWidth
    implicitHeight: row.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: !forecast.hasLocation ? qsTr("Weather, no location set")
        : forecast.ready ? qsTr("Weather in %1, %2, %3").arg(values.location).arg(values.temp).arg(values.condition_text)
        : qsTr("Weather in %1").arg(values.location)
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()

    Component.onDestruction: popup.hide()

    WeatherForecast {
        id: forecast

        locationId: weather.settings.locationId
        units: weather.settings.units
        forecastDays: weather.settings.forecastDays
        updateInterval: weather.settings.updateInterval
        hideDecimal: weather.settings.hideDecimal
        timeFormat: weather.settings.timeFormat
    }

    Hotkey {
        keys: weather.settings.hotkey
        onActivated: weather.togglePopup()
    }

    Connections {
        target: weather.Window.window

        function onVisibleChanged() {
            if (!weather.Window.window?.visible)
                popup.hide()
        }

        function onXChanged() {
            if (popup.visible)
                weather.placePopup()
        }

        function onYChanged() {
            if (popup.visible)
                weather.placePopup()
        }
    }

    // Keep the popup next to the widget when its height changes
    Connections {
        target: popup

        function onHeightChanged() {
            if (popup.visible)
                weather.placePopup()
        }
    }

    // An item in the context menu of text fields. The size of its icon is menuIconSize.
    component FieldMenuItem: MenuItem {
        icon.width: weather.settings.menuIconSize
        icon.height: weather.settings.menuIconSize
    }

    component Glyph: Text {
        textFormat: Text.PlainText
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        font.family: weather.settings.iconFont.family
        font.weight: weather.settings.iconFont.weight
        font.variableAxes: weather.settings.iconFont.variableAxes
    }

    component Picture: Image {
        property string condition

        source: weather.picture(condition)
        sourceSize: Qt.size(width, height)
        fillMode: Image.PreserveAspectFit
    }

    // The chance of rain or snow with an icon
    component Chance: Row {
        id: chanceRow

        property var value

        spacing: 2
        visible: Number.isFinite(value)

        IconImage {
            anchors.verticalCenter: parent.verticalCenter
            width: 9
            height: 9
            sourceSize: Qt.size(width, height)
            source: Qt.resolvedUrl("icons/drop.svg")
            color: weather.settings.rainColor
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: weather.chance(chanceRow.value)
            color: weather.settings.rainColor
            font: weather.settings.popupSmallFont
        }
    }

    // Text in the popup with the primary or secondary color. Long text is elided.
    component PopupText: Text {
        property bool muted: false

        textFormat: Text.PlainText
        elide: Text.ElideRight
        color: muted ? weather.settings.popupTertiaryTextColor : weather.settings.popupTextColor
        font: weather.settings.popupFont
    }

    // A line between the sections of the popup
    component Divider: Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: weather.settings.popupDividerColor
    }

    // A card with a distance of 16 px to the edge of the popup
    component Card: Rectangle {
        Layout.fillWidth: true
        Layout.leftMargin: 16
        Layout.rightMargin: 16
        radius: 8
        color: weather.settings.popupCardColor
        border.width: 1
        border.color: weather.settings.popupCardBorderColor
    }

    component Link: Text {
        id: link

        signal clicked

        color: linkArea.containsMouse ? weather.settings.popupTextColor : weather.settings.popupSecondaryTextColor
        font: weather.settings.popupSmallFont
        Accessible.role: Accessible.Link
        Accessible.name: text
        Accessible.onPressAction: link.clicked()

        MouseArea {
            id: linkArea

            anchors.fill: parent
            anchors.margins: -8
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: link.clicked()
        }
    }

    Row {
        id: row

        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Picture {
            objectName: "picture"
            y: Math.round((parent.height - height) / 2)
            width: weather.settings.iconSize
            height: weather.settings.iconSize
            visible: weather.settings.showIcon && weather.glyph === ""
            condition: forecast.condition
            opacity: forecast.ready ? 1 : 0.55
        }

        Glyph {
            objectName: "glyph"
            y: Math.round((parent.height - height) / 2)
            width: weather.settings.iconSize
            height: weather.settings.iconSize
            visible: weather.settings.showIcon && weather.glyph !== ""
            text: weather.glyph
            color: weather.settings.textColor
            opacity: forecast.ready ? 1 : 0.55
            font.pixelSize: weather.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && (!weather.bar.vertical || !weather.settings.showIcon)
            text: weather.text
            textFormat: Text.PlainText
            color: weather.settings.textColor
            font: weather.settings.font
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
                weather.togglePopup()
            else
                weather.showAlternate = !weather.showAlternate
        }
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: weather.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: !forecast.hasLocation ? qsTr("Choose a location for the forecast")
            : forecast.ready ? [weather.values.location, weather.values.condition_text,
                qsTr("Min %1 / Max %2").arg(weather.values.min_temp).arg(weather.values.max_temp)].join("\n")
            : forecast.error || qsTr("Fetching the forecast...")
        // On the side facing away from the screen edge
        x: weather.edge === "left" ? weather.width + 6 : weather.edge === "right" ? -implicitWidth - 6 : (weather.width - implicitWidth) / 2
        y: weather.bar.vertical ? (weather.height - implicitHeight) / 2 : weather.edge === "bottom" ? -implicitHeight - 6 : weather.height + 6
    }

    BackdropPopup {
        id: popup

        property real reveal: 0
        // The day shown in the hourly graph
        property int day: 0
        // True while the user is searching for a new location
        property bool choosing: false
        readonly property bool picking: choosing || !forecast.hasLocation
        readonly property string error: picking ? forecast.searchError : forecast.error
        readonly property var today: forecast.days[0] ?? ({})
        // The name and value of each reading
        readonly property var readings: [
            [qsTr("Humidity"), weather.values.humidity],
            [qsTr("Wind"), weather.values.wind],
            [qsTr("Rain"), weather.values.precipitation_probability],
            [qsTr("Sunrise"), today.sunriseText ?? "--"],
            [qsTr("Sunset"), today.sunsetText ?? "--"]
        ]

        objectName: "popup"
        title: qsTr("Weather")
        width: weather.settings.popupWidth
        // Limited to the height of the screen. The list of days scrolls instead.
        height: Math.min(popupContent.implicitHeight, weather.Screen.desktopAvailableHeight - 40)
        anchor: weather
        font: weather.settings.popupFont
        theme: weather.theme
        backdropItem: surface
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: weather.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: weather.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }
        onDayChanged: hourlyFlick.contentX = 0

        Rectangle {
            id: surface

            anchors.fill: parent
            radius: weather.settings.popupRadius
            color: weather.settings.popupColor
            border.width: 1
            border.color: weather.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: weather.edge === "bottom" ? Item.Bottom : weather.edge === "left" ? Item.Left
                : weather.edge === "right" ? Item.Right : Item.Top

            ColumnLayout {
                id: popupContent

                anchors.fill: parent
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 10
                    Layout.topMargin: 12
                    Layout.bottomMargin: 10
                    spacing: 8

                    Column {
                        Layout.fillWidth: true

                        PopupText {
                            width: parent.width
                            text: popup.picking ? qsTr("Choose a location") : forecast.location.name ?? ""
                            font: weather.settings.popupTitleFont
                        }

                        PopupText {
                            width: parent.width
                            visible: !popup.picking && text !== ""
                            text: forecast.location.region ?? ""
                            muted: true
                            font: weather.settings.popupSmallFont
                        }
                    }

                    Item {
                        objectName: "refresh"
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
                        visible: !popup.picking
                        enabled: !forecast.loading
                        opacity: enabled ? 1 : 0.4
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Refresh")
                        Accessible.onPressAction: forecast.refresh()
                        ToolTip.visible: refreshArea.containsMouse
                        ToolTip.delay: 500
                        ToolTip.text: qsTr("Refresh")

                        Rectangle {
                            anchors.fill: parent
                            radius: 4
                            color: refreshArea.containsMouse ? weather.settings.popupHoverColor : "transparent"
                        }

                        Glyph {
                            anchors.fill: parent
                            text: weather.settings.popupIcons.refresh
                            color: refreshArea.containsMouse ? weather.settings.popupTextColor : weather.settings.popupTertiaryTextColor
                            font.family: weather.settings.popupIconFont.family
                            font.weight: weather.settings.popupIconFont.weight
                            font.variableAxes: weather.settings.popupIconFont.variableAxes
                            font.pixelSize: weather.settings.popupIconSize
                        }

                        MouseArea {
                            id: refreshArea

                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: forecast.refresh()
                        }
                    }
                }

                // The line below the header, which is also used for the loading animation
                LoadingLine {
                    Layout.fillWidth: true
                    running: popup.picking ? forecast.searching : forecast.loading
                    trackColor: weather.settings.popupDividerColor
                }

                PopupText {
                    objectName: "error"
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.topMargin: 6
                    visible: popup.error !== ""
                    text: popup.error
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignHCenter
                    color: weather.settings.errorColor
                    font: weather.settings.popupSmallFont
                }

                PopupText {
                    objectName: "placeholder"
                    Layout.fillWidth: true
                    Layout.topMargin: 24
                    Layout.bottomMargin: 24
                    visible: !popup.picking && !forecast.ready
                    text: forecast.loading ? qsTr("Fetching the forecast...") : qsTr("The forecast is not available")
                    horizontalAlignment: Text.AlignHCenter
                    muted: true
                }

                ColumnLayout {
                    objectName: "forecast"
                    Layout.fillWidth: true
                    // On a small screen, the list of days gets smaller
                    Layout.fillHeight: true
                    visible: !popup.picking && forecast.ready
                    spacing: 0

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 16
                        Layout.rightMargin: 16
                        Layout.topMargin: 12
                        Layout.bottomMargin: 14
                        spacing: 14

                        Picture {
                            Layout.preferredWidth: 52
                            Layout.preferredHeight: 52
                            condition: forecast.condition
                        }

                        PopupText {
                            objectName: "temperature"
                            text: weather.degrees(forecast.current.temperature)
                            font: weather.settings.temperatureFont
                        }

                        Column {
                            Layout.fillWidth: true
                            spacing: 2

                            PopupText {
                                width: parent.width
                                text: weather.values.condition_text
                                font: weather.settings.forecastFont
                            }

                            PopupText {
                                width: parent.width
                                text: qsTr("High %1 · Low %2 · Feels %3").arg(weather.whole(popup.today.high))
                                    .arg(weather.whole(popup.today.low)).arg(weather.whole(forecast.current.feelsLike))
                                color: weather.settings.popupSecondaryTextColor
                                font: weather.settings.popupSmallFont
                            }
                        }
                    }

                    // The readings with the name below the value
                    Card {
                        implicitHeight: readingRow.implicitHeight + 20

                        RowLayout {
                            id: readingRow

                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 4
                            uniformCellSizes: true

                            Repeater {
                                model: popup.readings

                                delegate: Column {
                                    id: reading

                                    required property var modelData

                                    Layout.fillWidth: true
                                    spacing: 2
                                    Accessible.role: Accessible.StaticText
                                    Accessible.name: `${modelData[0]}: ${modelData[1]}`

                                    PopupText {
                                        width: parent.width
                                        horizontalAlignment: Text.AlignHCenter
                                        text: reading.modelData[1]
                                        font: weather.settings.readingFont
                                    }

                                    PopupText {
                                        width: parent.width
                                        horizontalAlignment: Text.AlignHCenter
                                        text: reading.modelData[0]
                                        muted: true
                                        font: weather.settings.popupSmallFont
                                    }
                                }
                            }
                        }
                    }

                    Flickable {
                        id: dayList

                        // The lowest and highest temperature of all days. The bars are scaled to this range.
                        readonly property real low: Math.min(...forecast.days.map(day => day.low).filter(Number.isFinite))
                        readonly property real high: Math.max(...forecast.days.map(day => day.high).filter(Number.isFinite))

                        function position(value: real): real {
                            return high > low ? Math.max(0, Math.min((value - low) / (high - low), 1)) : 0.5
                        }

                        Layout.fillWidth: true
                        // The only part that gets smaller on a small screen. It always shows at least two days.
                        Layout.fillHeight: true
                        Layout.preferredHeight: Math.min(contentHeight, weather.settings.maxListHeight)
                        Layout.minimumHeight: Math.min(contentHeight, 64)
                        // Aligned with the edges of the cards. The text has the same padding as in a card.
                        Layout.leftMargin: 16
                        Layout.rightMargin: 16
                        Layout.topMargin: 8
                        Layout.bottomMargin: 8
                        clip: true
                        contentHeight: dayColumn.implicitHeight
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {}

                        Column {
                            id: dayColumn

                            width: dayList.width

                            Repeater {
                                objectName: "days"
                                model: forecast.days

                                delegate: Item {
                                    id: dayRow

                                    required property var modelData
                                    required property int index
                                    // Only days after today are shown as selected, because today is the default
                                    readonly property bool selected: weather.settings.showHourly && index > 0 && popup.day === index

                                    width: dayColumn.width
                                    height: 32
                                    Accessible.role: Accessible.Button
                                    Accessible.name: `${weather.dayName(index, modelData.weekday, Locale.LongFormat)}, ${modelData.text}, `
                                        + qsTr("high %1, low %2").arg(modelData.highText).arg(modelData.lowText)
                                    Accessible.onPressAction: popup.day = index
                                    ToolTip.visible: dayArea.containsMouse
                                    ToolTip.delay: 500
                                    ToolTip.text: modelData.text

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: 4
                                        color: dayRow.selected ? weather.settings.popupSelectedColor
                                            : dayArea.containsMouse && weather.settings.showHourly ? weather.settings.popupHoverColor : "transparent"
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 12
                                        spacing: 10

                                        PopupText {
                                            Layout.preferredWidth: 52
                                            text: weather.dayName(dayRow.index, dayRow.modelData.weekday, Locale.ShortFormat)
                                            font: weather.settings.forecastFont
                                        }

                                        Picture {
                                            Layout.preferredWidth: 20
                                            Layout.preferredHeight: 20
                                            condition: dayRow.modelData.condition
                                        }

                                        Item {
                                            Layout.preferredWidth: 44
                                            Layout.fillHeight: true

                                            Chance {
                                                anchors.verticalCenter: parent.verticalCenter
                                                value: dayRow.modelData.precipitationChance
                                            }
                                        }

                                        PopupText {
                                            Layout.preferredWidth: 34
                                            horizontalAlignment: Text.AlignRight
                                            text: weather.whole(dayRow.modelData.low)
                                            color: weather.settings.popupSecondaryTextColor
                                            font: weather.settings.forecastFont
                                        }

                                        Item {
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 4

                                            Rectangle {
                                                anchors.fill: parent
                                                radius: 2
                                                color: Qt.alpha(weather.settings.popupTextColor, 0.1)
                                            }

                                            Rectangle {
                                                id: span

                                                readonly property real from: dayList.position(dayRow.modelData.low)
                                                readonly property real to: dayList.position(dayRow.modelData.high)

                                                x: from * parent.width
                                                width: Math.max(height, (to - from) * parent.width)
                                                height: parent.height
                                                radius: 2
                                                visible: Number.isFinite(dayRow.modelData.low) && Number.isFinite(dayRow.modelData.high)
                                                // The part of the cold to warm gradient that matches the temperatures
                                                // of this day
                                                gradient: Gradient {
                                                    orientation: Gradient.Horizontal

                                                    GradientStop { position: 0; color: weather.warmth(span.from) }
                                                    GradientStop { position: 1; color: weather.warmth(span.to) }
                                                }
                                            }

                                            // Marks the current temperature on the bar of today
                                            Rectangle {
                                                x: dayList.position(forecast.current.temperature) * parent.width - width / 2
                                                y: (parent.height - height) / 2
                                                width: 8
                                                height: 8
                                                radius: 4
                                                visible: dayRow.index === 0 && Number.isFinite(forecast.current.temperature)
                                                color: weather.settings.markerColor
                                                border.width: 2
                                                border.color: weather.settings.popupTextColor
                                            }
                                        }

                                        PopupText {
                                            Layout.preferredWidth: 34
                                            horizontalAlignment: Text.AlignRight
                                            text: weather.whole(dayRow.modelData.high)
                                            font: weather.settings.forecastFont
                                        }
                                    }

                                    MouseArea {
                                        id: dayArea

                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: weather.settings.showHourly ? Qt.PointingHandCursor : Qt.ArrowCursor
                                        onClicked: {
                                            if (weather.settings.showHourly)
                                                popup.day = dayRow.index
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Separates the hours of the selected day from the list of days
                    Divider {
                        Layout.leftMargin: 16
                        Layout.rightMargin: 16
                        visible: hourly.visible
                    }

                    // A graph of the temperature or the chance of rain or snow. The values are shown above the line.
                    // Below the graph there are rows with the picture, the other value and the time of each hour.
                    Item {
                        id: hourly

                        // The value shown in the graph: temperature, rain or snow
                        property string metric: "temperature"
                        readonly property bool chances: metric !== "temperature"
                        // For today, start with the current hour. For other days, show all hours.
                        readonly property var hours: (popup.day === 0 ? forecast.upcoming : forecast.hours[popup.day] ?? [])
                            .filter(hour => Number.isFinite(hour.temperature))
                        // Shows as many full hours as possible and divides the width between them
                        readonly property real hourWidth: {
                            const width = hourlyFlick.width
                            return width / Math.max(1, Math.floor(width / weather.settings.hourWidth))
                        }
                        readonly property real contentWidth: hours.length * hourWidth
                        readonly property var temperatures: hours.map(hour => hour.temperature)
                        readonly property var values: metric === "rain" ? hours.map(hour => hour.rainChance ?? 0)
                            : metric === "snow" ? hours.map(hour => hour.snowChance ?? 0) : temperatures
                        // Temperatures use the full height of the graph. Chances always use the range from 0 to 100%.
                        readonly property real low: chances ? 0 : Math.min(...values)
                        readonly property real high: chances ? 100 : Math.max(...values)
                        // The top and bottom of the line. The area below it fades out above the pictures.
                        readonly property real graphTop: 20
                        readonly property real graphBottom: 36
                        readonly property real fillBottom: 56
                        readonly property var points: values.map((value, index) => Qt.point(
                            (index + 0.5) * hourWidth,
                            graphBottom - (high > low ? (value - low) / (high - low) : 0.5) * (graphBottom - graphTop)))
                        // The line continues horizontally before the first and after the last hour, so that it reaches
                        // both edges
                        readonly property string line: points.length < 2 ? ""
                            : `M 0 ${points[0].y} L ${weather.spline(points).slice(2)} L ${contentWidth} ${points[points.length - 1].y}`
                        readonly property string area: line === "" ? ""
                            : `${line} L ${contentWidth} ${fillBottom} L 0 ${fillBottom} Z`
                        // The scroll distance that isn't enough for a whole hour yet
                        property real wheelRest: 0

                        // Scrolls in whole hours, so that none of them is cut off at the edges
                        function scrollTo(index: real) {
                            const end = Math.max(0, hourlyFlick.contentWidth - hourlyFlick.width)
                            hourlyFlick.contentX = Math.max(0, Math.min(Math.round(index) * hourWidth, end))
                        }

                        objectName: "hourly"
                        Layout.fillWidth: true
                        Layout.leftMargin: 16
                        Layout.rightMargin: 16
                        Layout.topMargin: 10
                        Layout.bottomMargin: 10
                        implicitHeight: metrics.height + 2 + 116
                        visible: weather.settings.showHourly && hours.length > 0

                        Row {
                            id: metrics

                            anchors.right: parent.right
                            spacing: 4

                            Repeater {
                                model: [["temperature", qsTr("Temperature")], ["rain", qsTr("Rain")], ["snow", qsTr("Snow")]]

                                delegate: Rectangle {
                                    id: metricButton

                                    required property var modelData
                                    readonly property bool chosen: hourly.metric === modelData[0]

                                    width: metricText.implicitWidth + 20
                                    height: 26
                                    radius: 13
                                    color: chosen ? weather.settings.popupSelectedColor : metricArea.containsMouse ? weather.settings.popupHoverColor : "transparent"
                                    Accessible.role: Accessible.RadioButton
                                    Accessible.name: modelData[1]
                                    Accessible.checked: chosen
                                    Accessible.onPressAction: hourly.metric = modelData[0]

                                    PopupText {
                                        id: metricText

                                        anchors.centerIn: parent
                                        text: metricButton.modelData[1]
                                        color: metricButton.chosen ? weather.settings.popupTextColor : weather.settings.popupSecondaryTextColor
                                        font: weather.settings.popupSmallFont
                                    }

                                    MouseArea {
                                        id: metricArea

                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: hourly.metric = metricButton.modelData[0]
                                    }
                                }
                            }
                        }

                        Flickable {
                            id: hourlyFlick

                            anchors.top: metrics.bottom
                            anchors.topMargin: 2
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            contentWidth: hourly.contentWidth
                            contentHeight: height
                            flickableDirection: Flickable.HorizontalFlick
                            boundsBehavior: Flickable.StopAtBounds
                            clip: true
                            onMovementEnded: hourly.scrollTo(contentX / hourly.hourWidth)

                            Shape {
                                width: hourly.contentWidth
                                height: hourlyFlick.height
                                preferredRendererType: Shape.CurveRenderer

                                // The line and the area below it, which fades out. The line is slightly brighter.
                                ShapePath {
                                    strokeColor: "transparent"
                                    fillGradient: LinearGradient {
                                        y1: hourly.graphTop
                                        y2: hourly.fillBottom

                                        GradientStop { position: 0; color: Qt.alpha(weather.settings.coldColor, 0.45) }
                                        GradientStop { position: 1; color: Qt.alpha(weather.settings.coldColor, 0) }
                                    }

                                    PathSvg { path: hourly.area }
                                }

                                ShapePath {
                                    fillColor: "transparent"
                                    strokeColor: Qt.alpha(weather.settings.coldColor, 0.75)
                                    strokeWidth: 1.5

                                    PathSvg { path: hourly.line }
                                }
                            }

                            Repeater {
                                model: hourly.hours

                                delegate: Item {
                                    id: hour

                                    required property var modelData
                                    required property int index
                                    readonly property real lineY: hourly.points[index]?.y ?? hourly.graphBottom

                                    x: index * hourly.hourWidth
                                    width: hourly.hourWidth
                                    height: hourlyFlick.height
                                    Accessible.role: Accessible.StaticText
                                    Accessible.name: [modelData.now ? qsTr("Now") : modelData.timeText, modelData.text,
                                        modelData.temperatureText, weather.chance(modelData.precipitationChance)]
                                        .filter(part => part).join(", ")

                                    PopupText {
                                        width: parent.width
                                        y: hour.lineY - height - 3
                                        horizontalAlignment: Text.AlignHCenter
                                        text: hourly.chances ? weather.chance(hourly.values[hour.index]) : weather.whole(hour.modelData.temperature)
                                        font: weather.settings.forecastFont
                                    }

                                    Picture {
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        y: 58
                                        width: 24
                                        height: 24
                                        condition: hour.modelData.condition
                                    }

                                    // Shows the chance of rain or snow if the graph shows temperatures, otherwise the
                                    // temperature
                                    Item {
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        y: 84
                                        width: hourly.chances ? hourTemperature.implicitWidth : hourChance.width
                                        height: 14

                                        Chance {
                                            id: hourChance

                                            anchors.centerIn: parent
                                            visible: !hourly.chances && Number.isFinite(value)
                                            value: hour.modelData.precipitationChance
                                        }

                                        PopupText {
                                            id: hourTemperature

                                            anchors.centerIn: parent
                                            visible: hourly.chances
                                            text: weather.whole(hour.modelData.temperature)
                                            muted: true
                                            font: weather.settings.popupSmallFont
                                        }
                                    }

                                    PopupText {
                                        width: parent.width
                                        y: 100
                                        horizontalAlignment: Text.AlignHCenter
                                        text: hour.modelData.now ? qsTr("Now") : hour.modelData.timeText
                                        muted: !hour.modelData.now
                                        font: hour.modelData.now ? weather.settings.nowFont : weather.settings.hourFont
                                    }
                                }
                            }
                        }

                        // The mouse wheel scrolls the graph horizontally, one hour per notch
                        MouseArea {
                            anchors.fill: hourlyFlick
                            acceptedButtons: Qt.NoButton
                            onWheel: wheel => {
                                if (wheel.angleDelta.y === 0) {
                                    wheel.accepted = false
                                    return
                                }
                                hourly.wheelRest += wheel.angleDelta.y
                                const notches = Math.trunc(hourly.wheelRest / 120)
                                if (notches === 0)
                                    return
                                hourly.wheelRest -= notches * 120
                                hourly.scrollTo(Math.round(hourlyFlick.contentX / hourly.hourWidth) - notches)
                            }
                        }
                    }
                }

                ColumnLayout {
                    objectName: "search"
                    Layout.fillWidth: true
                    visible: popup.picking
                    spacing: 0

                    // The context menu of the text fields. It contains the editing functions and uses the style of the
                    // widget.
                    Menu {
                        id: fieldMenu

                        readonly property TextField editor: parent as TextField
                        readonly property bool editable: !(editor?.readOnly ?? true)
                        readonly property bool selected: (editor?.selectedText.length ?? 0) > 0

                        // Uses its own window, so that it can extend beyond the popup
                        popupType: Popup.Window
                        // The window of the menu is reused, and Windows may show it behind the popup. Raise it before
                        // it is shown.
                        onAboutToShow: contentItem.Window.window?.raise()
                        // Fades in. The style would let the menu grow from a third of its height instead.
                        enter: Transition {
                            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: weather.settings.menuOpenDuration; easing.type: Easing.OutCubic }
                        }
                        topInset: 0
                        leftInset: 0
                        rightInset: 0
                        bottomInset: 0
                        font: weather.settings.menuFont
                        // Only set the active and inactive colors, so that disabled controls keep the ones from the
                        // style
                        palette.active.text: weather.settings.menuTextColor
                        palette.inactive.text: weather.settings.menuTextColor

                        background: Rectangle {
                            implicitWidth: weather.settings.menuWidth
                            radius: weather.settings.menuRadius
                            color: weather.settings.menuColor
                            border.color: weather.settings.menuBorderColor
                        }

                        FieldMenuItem {
                            text: qsTr("Undo")
                            icon.name: "edit-undo"
                            enabled: fieldMenu.editor?.canUndo ?? false
                            onTriggered: fieldMenu.editor.undo()
                        }
                        FieldMenuItem {
                            text: qsTr("Redo")
                            icon.name: "edit-redo"
                            enabled: fieldMenu.editor?.canRedo ?? false
                            onTriggered: fieldMenu.editor.redo()
                        }
                        MenuSeparator {}
                        FieldMenuItem {
                            text: qsTr("Cut")
                            icon.name: "edit-cut"
                            enabled: fieldMenu.editable && fieldMenu.selected
                            onTriggered: fieldMenu.editor.cut()
                        }
                        FieldMenuItem {
                            text: qsTr("Copy")
                            icon.name: "edit-copy"
                            enabled: fieldMenu.selected
                            onTriggered: fieldMenu.editor.copy()
                        }
                        FieldMenuItem {
                            text: qsTr("Paste")
                            icon.name: "edit-paste"
                            enabled: fieldMenu.editable && (fieldMenu.editor?.canPaste ?? false)
                            onTriggered: fieldMenu.editor.paste()
                        }
                        FieldMenuItem {
                            text: qsTr("Delete")
                            icon.name: "edit-delete"
                            enabled: fieldMenu.editable && fieldMenu.selected
                            onTriggered: fieldMenu.editor.remove(fieldMenu.editor.selectionStart, fieldMenu.editor.selectionEnd)
                        }
                        MenuSeparator {}
                        FieldMenuItem {
                            text: qsTr("Select All")
                            icon.name: "edit-select-all"
                            onTriggered: fieldMenu.editor.selectAll()
                        }
                    }

                    TextField {
                        id: field

                        // fieldMenu is used instead of the default menu of Qt
                        ContextMenu.menu: null

                        // Opens the menu at the cursor. Whether this happens on press or on release depends on Windows.
                        TapHandler {
                            acceptedButtons: Qt.RightButton
                            onPressedChanged: {
                                if (pressed === (Application.styleHints.contextMenuTrigger === Qt.ContextMenuTrigger.Press))
                                    fieldMenu.popup(field)
                            }
                        }

                        objectName: "field"
                        Layout.fillWidth: true
                        Layout.leftMargin: 16
                        Layout.rightMargin: 16
                        Layout.topMargin: 12
                        placeholderText: qsTr("Search for a city")
                        // Use the text color from the theme of the bar, because it can be different from the one of the
                        // system
                        color: weather.settings.popupTextColor
                        placeholderTextColor: weather.settings.popupTertiaryTextColor
                        font: weather.settings.popupFont
                        Accessible.name: qsTr("Search for a city")
                        onTextChanged: forecast.search(text)
                        Keys.onReturnPressed: {
                            if (forecast.searchResults.length > 0)
                                weather.pick(forecast.searchResults[0])
                        }
                    }

                    PopupText {
                        objectName: "hint"
                        Layout.fillWidth: true
                        Layout.margins: 16
                        visible: places.count === 0 && text !== ""
                        text: field.text.split(",")[0].trim().length < 2
                            ? qsTr("Type the name of a city. A region after a comma narrows it down, as in Paris, Texas.")
                            : forecast.searching ? qsTr("Searching...") : forecast.searchError !== "" ? "" : qsTr("No places found")
                        wrapMode: Text.WordWrap
                        horizontalAlignment: Text.AlignHCenter
                        muted: true
                        font: weather.settings.popupSmallFont
                    }

                    Flickable {
                        id: results

                        objectName: "results"
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(contentHeight, 280)
                        Layout.leftMargin: 16
                        Layout.rightMargin: 16
                        Layout.topMargin: 6
                        Layout.bottomMargin: 6
                        visible: places.count > 0
                        clip: true
                        contentHeight: resultColumn.implicitHeight
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {}

                        Column {
                            id: resultColumn

                            width: results.width
                            spacing: 2

                            Repeater {
                                id: places

                                model: forecast.searchResults

                                delegate: Item {
                                    id: place

                                    required property var modelData

                                    width: resultColumn.width
                                    height: 44
                                    Accessible.role: Accessible.Button
                                    Accessible.name: [modelData.name, modelData.region].filter(part => part).join(", ")
                                    Accessible.onPressAction: weather.pick(modelData)

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: 6
                                        color: placeArea.containsMouse ? weather.settings.popupHoverColor : "transparent"
                                    }

                                    Column {
                                        x: 12
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: parent.width - 24

                                        PopupText {
                                            width: parent.width
                                            text: place.modelData.name
                                        }

                                        PopupText {
                                            width: parent.width
                                            visible: text !== ""
                                            text: place.modelData.region
                                            muted: true
                                            font: weather.settings.popupSmallFont
                                        }
                                    }

                                    MouseArea {
                                        id: placeArea

                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: weather.pick(place.modelData)
                                    }
                                }
                            }
                        }
                    }
                }

                // The darker footer, like in the GitHub popup
                Rectangle {
                    Layout.fillWidth: true
                    Layout.topMargin: popup.picking ? 6 : 0
                    Layout.leftMargin: 1
                    Layout.rightMargin: 1
                    Layout.bottomMargin: 1
                    implicitHeight: 40
                    bottomLeftRadius: weather.settings.popupRadius - 1
                    bottomRightRadius: weather.settings.popupRadius - 1
                    color: weather.settings.popupSecondaryBackgroundColor

                    Divider { width: parent.width }

                    Link {
                        objectName: "changeLocation"
                        x: 16
                        anchors.verticalCenter: parent.verticalCenter
                        visible: !popup.picking || forecast.hasLocation
                        text: popup.picking ? qsTr("Cancel") : qsTr("Change location")
                        onClicked: {
                            if (popup.picking)
                                popup.choosing = false
                            else
                                weather.chooseLocation()
                        }
                    }

                    PopupText {
                        objectName: "updated"
                        anchors.right: parent.right
                        anchors.rightMargin: 16
                        anchors.verticalCenter: parent.verticalCenter
                        visible: !popup.picking && weather.updated !== ""
                        text: qsTr("Updated %1").arg(weather.updated)
                        muted: true
                        font: weather.settings.popupSmallFont
                    }
                }
            }
        }
    }
}
