pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: battery

    component PopupIcons: QtObject {
        property string energySaver
    }

    component Settings: QtObject {
        required property Theme theme

        // Placeholders: {percent} {time_remaining} {is_charging} {power} {voltage} {capacity} {full_capacity}
        // {designed_capacity} {temperature} {cycle_count} {health} {chemistry}. Leave it empty to show only the icon.
        // Right-click switches to the alternative label.
        property string label: "{percent}%"
        property string alternateLabel: "{percent}% | remaining: {time_remaining}"
        property int updateInterval: 5000
        // Show {time_remaining} in words, for example "2 hours" instead of H:MM:SS
        property bool timeRemainingNatural: false
        property string timeRemainingUnlimited: "unlimited"
        // Hide the widget if there is no battery. If this is off, it shows a message instead.
        property bool hideUnsupported: true
        // The highest percentage for each status. Everything above high counts as full.
        property int criticalThreshold: 10
        property int lowThreshold: 25
        property int mediumThreshold: 75
        property int highThreshold: 95
        // Icons from empty to full. The percentage is divided evenly between them, so you can use any number of icons.
        property list<string> batteryIcons: ["\ue850", "\ue851", "\ue852", "\ue853", "\ue854", "\ue855", "\ue856", "\ue857", "\ue858", "\ue859", "\ue83f"]
        property list<string> chargingIcons: ["\ue85a", "\ue85b", "\ue85c", "\ue85d", "\ue85e", "\ue85f", "\ue860", "\ue861", "\ue862", "\ue83e", "\uea93"]
        // Blink the charging icon while the battery is charging
        property bool blinkCharging: true
        property int blinkInterval: 500

        // Text on the bar. By default it uses the color of the theme and the font of the bar. Properties set in font
        // override the bar's font.
        property color textColor: theme.colors.text
        property font font
        // Icon on the bar. By default it uses the icon font of the theme. You can override single font properties.
        property int iconSize: theme.bar.iconFont.pixelSize
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
        // Icon colors for each status and for blinking
        property color criticalColor: theme.colors.critical
        property color lowColor: theme.colors.warning
        property color mediumColor: textColor
        property color highColor: textColor
        property color fullColor: textColor
        property color chargingColor: textColor
        property color blinkingColor: theme.colors.success

        property int popupWidth: 400
        // Whether the usage of apps includes the time when the PC was plugged in. This can also be changed in the
        // popup.
        property bool countPluggedIn: false
        // If the list of apps is higher than this, it can be scrolled
        property int maxListHeight: 140
        // Colors of the charge indicator and the history chart
        property color onBatteryColor: theme.colors.accent
        property color pluggedInColor: theme.colors.success
        property color errorColor: theme.colors.critical
        property color activeColor: theme.colors.accent
        // The popup. Defaults to the colors of the theme.
        property color popupColor: theme.popup.background
        property color popupBorderColor: theme.popup.border
        property color popupTextColor: theme.colors.text
        property color popupSecondaryTextColor: theme.colors.textSecondary
        property color popupTertiaryTextColor: theme.colors.textTertiary
        property color popupDividerColor: theme.colors.divider
        property color popupHoverColor: theme.colors.hover
        property color popupSelectedColor: theme.colors.selected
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
        // The percentage at the top, the power state next to it and the values of the readings
        property font percentFont
        percentFont.family: theme.popup.font.family
        percentFont.pixelSize: 28
        percentFont.weight: 500
        property font stateFont
        stateFont.family: theme.popup.font.family
        stateFont.pixelSize: 18
        stateFont.weight: 600
        property font readingFont
        readingFont.family: theme.popup.font.family
        readingFont.pixelSize: 14
        readingFont.weight: 600
        readonly property PopupIcons popupIcons: PopupIcons {
            energySaver: "\uec0a"
        }
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
        property int popupIconSize: 16
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: battery.theme
    }

    property bool showAlternate: false

    readonly property bool dark: theme.dark
    readonly property string edge: bar.edge

    readonly property var info: monitor.data
    readonly property bool shown: monitor.available || !settings.hideUnsupported
    readonly property bool pluggedIn: info.charging || info.pluggedIn
    // critical, low, medium, high or full, depending on the percentage
    readonly property string level: {
        const percent = info.percent
        if (percent <= settings.criticalThreshold)
            return "critical"
        if (percent <= settings.lowThreshold)
            return "low"
        if (percent <= settings.mediumThreshold)
            return "medium"
        if (percent <= settings.highThreshold)
            return "high"
        return "full"
    }
    // The level, or charging
    readonly property string status: info.charging ? "charging" : level
    readonly property color statusColor: ({
            critical: settings.criticalColor,
            low: settings.lowColor,
            medium: settings.mediumColor,
            high: settings.highColor,
            full: settings.fullColor,
            charging: settings.chargingColor
        })[status]
    readonly property string text: {
        if (!monitor.available)
            return "Battery info not available"
        return format(showAlternate ? settings.alternateLabel : settings.label)
    }

    function fixed(value: var, digits: int): string {
        return value === null || value === undefined ? "N/A" : Number(value).toFixed(digits)
    }

    function timeRemaining(): string {
        if (info.timeUnlimited)
            return settings.timeRemainingUnlimited
        if (info.timeUnknown)
            return "unknown"
        return settings.timeRemainingNatural ? info.timeNatural : info.timeText
    }

    function format(template: string): string {
        if (template === "")
            return ""
        const values = {
            percent: String(info.percent),
            time_remaining: timeRemaining(),
            is_charging: info.charging ? "yes" : "no",
            power: info.rate === null || info.rate === undefined ? "N/A" : Math.abs(info.rate).toFixed(1),
            voltage: fixed(info.voltage, 2),
            capacity: fixed(info.capacity, 0),
            full_capacity: fixed(info.fullCapacity, 0),
            designed_capacity: fixed(info.designedCapacity, 0),
            temperature: fixed(info.temperature, 1),
            cycle_count: fixed(info.cycleCount, 0),
            health: fixed(info.health, 1),
            chemistry: info.chemistry || "N/A"
        }
        return template.replace(/\{(\w+)\}/g, (match, key) => values[key] ?? match)
    }

    function placePopup() {
        popup.place(battery, edge, settings.popupGap, "center")
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
            return
        }
        PowerModes.refresh()
        placePopup()
        popup.open()
    }

    component PopupText: Text {
        textFormat: Text.PlainText
        elide: Text.ElideRight
        color: battery.settings.popupTextColor
        font: battery.settings.popupFont
    }

    component Glyph: Text {
        textFormat: Text.PlainText
        font.family: battery.settings.popupIconFont.family
        font.weight: battery.settings.popupIconFont.weight
        font.variableAxes: battery.settings.popupIconFont.variableAxes
    }

    // A button to switch between views
    component Choice: Rectangle {
        id: choice

        required property string text
        required property bool chosen

        signal clicked

        implicitWidth: choiceText.implicitWidth + 20
        implicitHeight: 26
        radius: 13
        color: chosen ? battery.settings.popupSelectedColor : choiceArea.containsMouse ? battery.settings.popupHoverColor : "transparent"
        Accessible.role: Accessible.RadioButton
        Accessible.name: text
        Accessible.checked: chosen
        Accessible.onPressAction: clicked()

        PopupText {
            id: choiceText

            anchors.centerIn: parent
            text: choice.text
            color: choice.chosen ? battery.settings.popupTextColor : battery.settings.popupSecondaryTextColor
            font: battery.settings.popupSmallFont
        }

        MouseArea {
            id: choiceArea

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: choice.clicked()
        }
    }

    implicitWidth: shown ? row.implicitWidth : 0
    implicitHeight: shown ? row.implicitHeight : 0
    visible: shown
    Accessible.role: Accessible.Button
    Accessible.name: monitor.available ? `Battery ${info.percent}%${info.charging ? ", charging" : pluggedIn ? ", plugged in" : ""}`
        : "Battery info not available"
    Accessible.onPressAction: togglePopup()

    Component.onDestruction: popup.hide()

    BatteryMonitor {
        id: monitor

        updateInterval: battery.settings.updateInterval
    }

    Connections {
        target: battery.Window.window

        function onVisibleChanged() {
            if (!battery.Window.window?.visible)
                popup.hide()
        }

        function onXChanged() {
            if (popup.visible)
                battery.placePopup()
        }

        function onYChanged() {
            if (popup.visible)
                battery.placePopup()
        }
    }

    Row {
        id: row

        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 4

        Text {
            id: icon

            property bool blinkOn: true
            readonly property list<string> icons: battery.pluggedIn ? battery.settings.chargingIcons : battery.settings.batteryIcons

            objectName: "icon"
            y: Math.round((parent.height - height) / 2)
            width: battery.settings.iconSize
            height: battery.settings.iconSize
            visible: monitor.available && text !== ""
            // Divide the percentage evenly between the available icons
            text: icons.length > 0 ? icons[Math.max(0, Math.min(icons.length - 1,
                Math.round(battery.info.percent / 100 * (icons.length - 1))))] : ""
            textFormat: Text.PlainText
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            font.family: battery.settings.iconFont.family
            font.weight: battery.settings.iconFont.weight
            font.variableAxes: battery.settings.iconFont.variableAxes
            font.pixelSize: battery.settings.iconSize
            color: blinkOn ? battery.statusColor : battery.settings.blinkingColor

            Behavior on color {
                ColorAnimation { duration: Math.min(150, battery.settings.blinkInterval / 2) }
            }

            // Only blink while charging, not when the battery is full and still plugged in
            Timer {
                interval: battery.settings.blinkInterval
                repeat: true
                running: icon.visible && battery.settings.blinkCharging && battery.info.charging
                onRunningChanged: {
                    if (!running)
                        icon.blinkOn = true
                }
                onTriggered: icon.blinkOn = !icon.blinkOn
            }
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && (!battery.bar.vertical || !icon.visible)
            text: battery.text
            textFormat: Text.PlainText
            color: battery.settings.textColor
            font: battery.settings.font
        }
    }

    MouseArea {
        anchors.fill: parent
        enabled: monitor.available
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        onClicked: mouse => {
            if (mouse.button === Qt.LeftButton)
                battery.togglePopup()
            else
                battery.showAlternate = !battery.showAlternate
        }
    }

    BackdropPopup {
        id: popup

        property real reveal: 0
        property bool countPluggedIn: battery.settings.countPluggedIn
        readonly property string powerState: battery.info.charging ? qsTr("Charging")
            : battery.pluggedIn ? qsTr("Plugged in") : qsTr("On battery")
        readonly property string powerDetail: {
            if (battery.info.charging)
                return ""
            if (battery.pluggedIn)
                return battery.info.percent === 100 ? qsTr("Fully charged") : qsTr("Not charging")
            const left = battery.info.timeRemaining
            if (left < 0)
                return qsTr("Estimating the time left")
            const minutes = Math.floor(left % 3600 / 60)
            return left < 3600 ? qsTr("%1 min left").arg(minutes)
                : qsTr("%1 h %2 min left").arg(Math.floor(left / 3600)).arg(minutes)
        }
        readonly property color chargeColor: battery.pluggedIn ? battery.settings.pluggedInColor
            : battery.level === "low" || battery.level === "critical" ? battery.statusColor : battery.settings.onBatteryColor

        // The name and value of every reading that the battery supports
        readonly property var readings: [
            [qsTr("Power"), battery.info.rate == null ? null : Math.abs(battery.info.rate), 1, " W"],
            [qsTr("Capacity"), battery.info.fullCapacity == null ? null : battery.info.fullCapacity / 1000, 1, " Wh"],
            [qsTr("Health"), battery.info.health, 0, "%"],
            [qsTr("Temp."), battery.info.temperature, 0, "°C"],
            [qsTr("Cycles"), battery.info.cycleCount, 0, ""]
        ].filter(([, value]) => Number.isFinite(value)).map(([name, value, digits, unit]) => [name, value.toFixed(digits) + unit])

        objectName: "popup"
        title: qsTr("Battery")
        width: battery.settings.popupWidth
        // Limited to the height of the screen. The list of apps scrolls instead.
        height: Math.min(popupContent.implicitHeight, battery.Screen.desktopAvailableHeight - 40)
        anchor: battery
        font: battery.settings.popupFont
        theme: battery.theme
        backdropItem: surface
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: battery.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: battery.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }
        onHeightChanged: {
            if (visible)
                battery.placePopup()
        }

        Rectangle {
            id: surface

            anchors.fill: parent
            radius: battery.settings.popupRadius
            color: battery.settings.popupColor
            border.width: 1
            border.color: battery.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: battery.edge === "bottom" ? Item.Bottom : battery.edge === "left" ? Item.Left
                : battery.edge === "right" ? Item.Right : Item.Top

            ColumnLayout {
                id: popupContent

                anchors.fill: parent
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 10
                    Layout.topMargin: 12
                    Layout.bottomMargin: 12
                    spacing: 8

                    PopupText {
                        Layout.fillWidth: true
                        text: qsTr("Battery")
                        font: battery.settings.popupTitleFont
                    }

                    Glyph {
                        text: battery.settings.popupIcons.energySaver
                        color: EnergySaver.active ? battery.settings.activeColor : battery.settings.popupSecondaryTextColor
                        font.pixelSize: battery.settings.popupIconSize
                    }

                    PopupText {
                        text: qsTr("Energy saver")
                        font: battery.settings.popupSmallFont
                    }

                    Switch {
                        objectName: "energySaver"
                        checkable: false
                        checked: EnergySaver.active
                        Accessible.name: qsTr("Energy saver")
                        onClicked: EnergySaver.setActive(!EnergySaver.active)
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: battery.settings.popupDividerColor
                }

                GridLayout {
                    id: summaryGrid

                    // With four or more readings, they are placed below the ring and use the full width
                    readonly property bool beside: popup.readings.length > 0 && popup.readings.length <= 3

                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.topMargin: 14
                    columnSpacing: 18
                    rowSpacing: 12
                    columns: 2

                    Rectangle {
                        id: ringTrack

                        Layout.row: 0
                        Layout.column: 0
                        Layout.rowSpan: summaryGrid.beside ? 2 : 1
                        implicitWidth: 100
                        implicitHeight: 100
                        radius: width / 2
                        color: "transparent"
                        border.width: 7
                        border.color: battery.settings.popupDividerColor

                        Shape {
                            anchors.fill: parent
                            visible: battery.info.percent > 0
                            preferredRendererType: Shape.CurveRenderer

                            ShapePath {
                                strokeColor: popup.chargeColor
                                strokeWidth: ringTrack.border.width
                                capStyle: ShapePath.RoundCap
                                fillColor: "transparent"

                                PathAngleArc {
                                    id: chargeArc

                                    centerX: ringTrack.radius
                                    centerY: ringTrack.radius
                                    radiusX: ringTrack.radius - ringTrack.border.width / 2
                                    radiusY: radiusX
                                    startAngle: -90
                                    sweepAngle: battery.info.percent * 3.6
                                }
                            }
                        }

                        // A soft highlight that moves clockwise along the charged part of the ring
                        Shape {
                            id: pulse

                            readonly property color pulseColor: Qt.lighter(popup.chargeColor, 1.8)
                            property real progress: 0

                            anchors.fill: parent
                            visible: popup.visible && battery.info.charging && battery.info.percent > 0
                            opacity: Math.min(1, progress * 8, (1 - progress) * 6)
                            preferredRendererType: Shape.CurveRenderer

                            SequentialAnimation on progress {
                                running: pulse.visible
                                loops: Animation.Infinite

                                NumberAnimation { from: 0; to: 1; duration: 1500; easing.type: Easing.InOutQuad }
                                PauseAnimation { duration: 500 }
                            }

                            ShapePath {
                                strokeWidth: ringTrack.border.width
                                capStyle: ShapePath.RoundCap
                                fillColor: "transparent"
                                strokeGradient: ConicalGradient {
                                    centerX: ringTrack.radius
                                    centerY: ringTrack.radius
                                    angle: 90 - pulse.progress * chargeArc.sweepAngle - 18

                                    GradientStop { position: 0; color: "transparent" }
                                    GradientStop { position: 0.05; color: pulse.pulseColor }
                                    GradientStop { position: 0.10; color: Qt.alpha(pulse.pulseColor, 0.55) }
                                    GradientStop { position: 0.23; color: "transparent" }
                                    GradientStop { position: 1; color: "transparent" }
                                }

                                PathAngleArc {
                                    centerX: chargeArc.centerX
                                    centerY: chargeArc.centerY
                                    radiusX: chargeArc.radiusX
                                    radiusY: radiusX
                                    startAngle: chargeArc.startAngle
                                    sweepAngle: chargeArc.sweepAngle
                                }
                            }
                        }

                        PopupText {
                            anchors.centerIn: parent
                            objectName: "percent"
                            text: `${battery.info.percent}%`
                            font: battery.settings.percentFont
                        }
                    }

                    ColumnLayout {
                        Layout.row: 0
                        Layout.column: 1
                        Layout.alignment: summaryGrid.beside ? Qt.AlignBottom : Qt.AlignVCenter
                        Layout.fillWidth: true
                        spacing: 1

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            PopupText {
                                objectName: "powerState"
                                Layout.fillWidth: true
                                text: popup.powerState
                                font: battery.settings.stateFont
                            }

                            ComboBox {
                                id: modeBox

                                readonly property string source: battery.pluggedIn ? "ac" : "dc"

                                function configuredMode(): string {
                                    return battery.pluggedIn ? PowerModes.acModeId : PowerModes.dcModeId
                                }

                                objectName: "powerMode"
                                visible: PowerModes.supported
                                enabled: !PowerModes.loading
                                model: PowerModes.modes
                                textRole: "name"
                                valueRole: "id"
                                currentIndex: model.findIndex(mode => mode.id === configuredMode())
                                displayText: currentValue === "efficiency" ? qsTr("Efficiency")
                                    : currentValue === "performance" ? qsTr("Performance") : currentText || qsTr("Power mode")
                                font: battery.settings.popupSmallFont
                                leftPadding: 12
                                topPadding: 0
                                bottomPadding: 0
                                implicitHeight: 26
                                popup.popupType: Popup.Window
                                // Windows can place the reused dropdown behind the popup, so raise it before it is
                                // shown
                                popup.onAboutToShow: modeBox.popup.contentItem.Window.window?.raise()
                                popup.width: 180
                                popup.x: modeBox.width - modeBox.popup.width
                                Accessible.name: battery.pluggedIn ? qsTr("Power mode when plugged in") : qsTr("Power mode on battery")
                                ToolTip.visible: hovered && !down
                                ToolTip.delay: 450
                                ToolTip.text: Accessible.name
                                onSourceChanged: modeBox.popup.close()
                                onActivated: index => {
                                    const selected = valueAt(index)
                                    if (selected !== configuredMode())
                                        PowerModes.setMode(selected, source)
                                }

                                contentItem: PopupText {
                                    text: modeBox.displayText
                                    font: modeBox.font
                                    verticalAlignment: Text.AlignVCenter
                                }

                                background: Rectangle {
                                    radius: height / 2
                                    color: modeBox.hovered || modeBox.down ? battery.settings.popupHoverColor : battery.settings.popupSelectedColor
                                }
                            }
                        }

                        PopupText {
                            objectName: "powerDetail"
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: popup.powerDetail
                            color: battery.settings.popupSecondaryTextColor
                            font: battery.settings.popupFont
                        }
                    }

                    RowLayout {
                        Layout.row: 1
                        Layout.column: summaryGrid.beside ? 1 : 0
                        Layout.columnSpan: summaryGrid.beside ? 1 : 2
                        Layout.alignment: Qt.AlignTop
                        Layout.fillWidth: true
                        visible: popup.readings.length > 0
                        spacing: 4
                        uniformCellSizes: true

                        Repeater {
                            model: popup.readings

                            delegate: ColumnLayout {
                                id: reading

                                required property var modelData

                                Layout.fillWidth: true
                                spacing: 1
                                Accessible.role: Accessible.StaticText
                                Accessible.name: `${modelData[0]}: ${modelData[1]}`

                                PopupText {
                                    Layout.fillWidth: true
                                    horizontalAlignment: summaryGrid.beside ? Text.AlignLeft : Text.AlignHCenter
                                    text: reading.modelData[0]
                                    color: battery.settings.popupSecondaryTextColor
                                    font: battery.settings.popupSmallFont
                                }

                                PopupText {
                                    Layout.fillWidth: true
                                    horizontalAlignment: summaryGrid.beside ? Text.AlignLeft : Text.AlignHCenter
                                    text: reading.modelData[1]
                                    font: battery.settings.readingFont
                                }
                            }
                        }
                    }
                }

                PopupText {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.topMargin: 8
                    visible: text !== ""
                    text: PowerModes.error
                    color: battery.settings.errorColor
                    font: battery.settings.popupSmallFont
                    wrapMode: Text.Wrap
                }

                // The chart always starts with the 24-hour view. BatteryHistory shows cached data while it refreshes.
                Loader {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.topMargin: 14
                    active: popup.visible
                    sourceComponent: historyPart
                }
            }
        }
    }

    Component {
        id: historyPart

        ColumnLayout {
            spacing: 0

            BatteryHistory {
                id: history

                hours: 24
                includePluggedIn: popup.countPluggedIn
            }

            LoadingLine {
                Layout.fillWidth: true
                running: history.loading
                color: battery.settings.activeColor
                trackColor: battery.settings.popupDividerColor
            }

            // The legend and the time range of the chart
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.topMargin: 10
                spacing: 4

                Repeater {
                    model: [[battery.settings.onBatteryColor, qsTr("On battery")], [battery.settings.pluggedInColor, qsTr("Plugged in")]]

                    delegate: Row {
                        id: legend

                        required property var modelData

                        Layout.rightMargin: 10
                        spacing: 6

                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 10
                            height: 3
                            radius: 1.5
                            color: legend.modelData[0]
                        }

                        PopupText {
                            text: legend.modelData[1]
                            color: battery.settings.popupSecondaryTextColor
                            font: battery.settings.popupSmallFont
                        }
                    }
                }

                Item {
                    Layout.fillWidth: true
                }

                Choice {
                    text: qsTr("24 hours")
                    chosen: history.hours === 24
                    onClicked: history.hours = 24
                }

                Choice {
                    text: qsTr("7 days")
                    chosen: history.hours === 168
                    onClicked: history.hours = 168
                }
            }

            // The charge level while the PC was on. Periods when it was off are left out.
            Item {
                id: chart

                // The time when the popup was opened
                readonly property real end: Date.now()
                readonly property real start: end - history.hours * 3600000
                // The periods when the PC was on, each with the total time of all periods before it
                readonly property var runs: {
                    const found = []
                    let run = null
                    const levels = history.levels
                    levels.forEach((level, index) => {
                        if (level.state === "off") {
                            run = null
                            return
                        }
                        if (!run) {
                            const last = found[found.length - 1]
                            run = { from: Math.max(start, level.stamp), before: last ? last.before + last.to - last.from : 0 }
                            found.push(run)
                        }
                        run.to = Math.max(run.from, levels[index + 1]?.stamp ?? end)
                    })
                    return found.length > 0 ? found : [{ from: start, to: end, before: 0 }]
                }
                // The segments of the line with the same power source. Periods when the PC was off have no width, so a
                // change of the level during that time is shown as a step.
                readonly property var stretches: {
                    const found = []
                    let stretch = null
                    // Accessing history.levels for every point would convert the whole list each time
                    const levels = history.levels
                    levels.forEach((level, index) => {
                        if (stretch?.pluggedIn !== level.pluggedIn) {
                            stretch = { pluggedIn: level.pluggedIn, points: [position(level.stamp, level.percent)] }
                            found.push(stretch)
                        }
                        const next = levels[index + 1] ?? { stamp: end, percent: battery.info.percent }
                        stretch.points.push(position(next.stamp, next.percent))
                    })
                    return found
                }
                // The total time the PC was on
                readonly property real onTime: {
                    const last = runs[runs.length - 1]
                    return last.before + last.to - last.from
                }
                // The labels: days are centered below their part of the chart, and hours are shown as often as there is
                // space
                readonly property var ticks: {
                    const week = history.hours > 24
                    const step = week ? 24 : [1, 2, 3].find(hours => hours * 3600000 / onTime * plot.width >= 56) ?? 6
                    const found = []
                    const at = new Date(start)
                    at.setHours(0, 0, 0, 0)
                    for (let from = at.getTime(); from < end; from = at.getTime()) {
                        const name = week ? Qt.locale().dayName(at.getDay(), Locale.ShortFormat)
                            : at.toLocaleTimeString(Qt.locale(), Locale.ShortFormat)
                        at.setHours(at.getHours() + step)
                        const left = timeX(Math.max(start, from))
                        if (week) {
                            const right = timeX(Math.min(end, at.getTime()))
                            if (right - left >= 28)
                                found.push([(left + right) / 2, name])
                        } else if (runs.some(run => run.from <= from && from <= run.to)
                                && !(left - found[found.length - 1]?.[0] < 56)) {
                            found.push([left, name])
                        }
                    }
                    return found
                }

                function timeX(stamp: real): real {
                    const run = runs.filter(run => run.from <= stamp).pop() ?? runs[0]
                    return (run.before + Math.min(stamp, run.to) - run.from) / onTime * plot.width
                }

                // Keeps the full width of the line inside the plot area
                function position(stamp: real, percent: real): point {
                    return Qt.point(timeX(stamp), 1 + (1 - percent / 100) * (plot.height - 2))
                }

                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.topMargin: 14
                implicitHeight: plot.height + 22
                Accessible.role: Accessible.Graphic
                Accessible.name: qsTr("Battery charge over time")

                Repeater {
                    model: [100, 50, 0]

                    delegate: Item {
                        id: gridLine

                        required property int modelData

                        y: Math.round((1 - modelData / 100) * (plot.height - 1))
                        width: chart.width

                        Rectangle {
                            width: plot.width
                            height: 1
                            color: battery.settings.popupDividerColor
                        }

                        PopupText {
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.top
                            text: `${gridLine.modelData}%`
                            color: battery.settings.popupTertiaryTextColor
                            font: battery.settings.popupSmallFont
                        }
                    }
                }

                Item {
                    id: plot

                    width: parent.width - 40
                    height: 80
                    // Clip the line, because the first level can be from before the start of the chart
                    clip: true

                    Repeater {
                        model: [false, true]

                        delegate: Shape {
                            id: charge

                            required property bool modelData
                            readonly property color lineColor: modelData ? battery.settings.pluggedInColor : battery.settings.onBatteryColor
                            readonly property var lines: chart.stretches.filter(stretch => stretch.pluggedIn === modelData)
                                .map(stretch => stretch.points)

                            function path(points: var): string {
                                return points.map(point => `${point.x} ${point.y}`).join(" L ")
                            }

                            anchors.fill: parent
                            preferredRendererType: Shape.CurveRenderer

                            ShapePath {
                                strokeWidth: -1
                                fillGradient: LinearGradient {
                                    y2: plot.height

                                    GradientStop { position: 0; color: Qt.alpha(charge.lineColor, 0.35) }
                                    GradientStop { position: 1; color: Qt.alpha(charge.lineColor, 0.05) }
                                }

                                PathSvg {
                                    path: charge.lines.map(points => `M ${points[0].x} ${plot.height} L ${charge.path(points)} `
                                        + `L ${points[points.length - 1].x} ${plot.height} Z`).join(" ")
                                }
                            }

                            ShapePath {
                                fillColor: "transparent"
                                strokeColor: charge.lineColor
                                strokeWidth: 2
                                capStyle: ShapePath.FlatCap
                                joinStyle: ShapePath.RoundJoin

                                PathSvg {
                                    path: charge.lines.map(points => `M ${charge.path(points)}`).join(" ")
                                }
                            }
                        }
                    }
                }

                Repeater {
                    model: chart.ticks

                    delegate: PopupText {
                        required property var modelData

                        x: Math.max(0, Math.min(modelData[0] - width / 2, plot.width - width))
                        anchors.bottom: parent?.bottom
                        text: modelData[1]
                        color: battery.settings.popupTertiaryTextColor
                        font: battery.settings.popupSmallFont
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: 14
                implicitHeight: 1
                color: battery.settings.popupDividerColor
            }

            // Whether the usage of apps includes the time when the PC was plugged in
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.topMargin: 9
                Layout.bottomMargin: 4
                spacing: 4

                PopupText {
                    Layout.fillWidth: true
                    text: qsTr("Energy use by app")
                    font: battery.settings.readingFont
                }

                Choice {
                    text: qsTr("On battery")
                    chosen: !popup.countPluggedIn
                    onClicked: popup.countPluggedIn = false
                }

                Choice {
                    text: qsTr("All")
                    chosen: popup.countPluggedIn
                    onClicked: popup.countPluggedIn = true
                }
            }

            // The height doesn't depend on the number of apps, so the popup keeps its size
            ListView {
                id: apps

                objectName: "apps"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredHeight: battery.settings.maxListHeight
                Layout.bottomMargin: 10
                clip: true
                model: history.apps
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}

                PopupText {
                    anchors.centerIn: parent
                    visible: apps.count === 0
                    text: history.loading ? qsTr("Reading the battery history...")
                        : history.error || (popup.countPluggedIn ? qsTr("No energy use recorded in this time")
                            : qsTr("No apps ran on battery in this time"))
                    color: history.error ? battery.settings.errorColor : battery.settings.popupTertiaryTextColor
                    font: battery.settings.popupSmallFont
                }

                delegate: Item {
                    id: app

                    required property var modelData

                    width: ListView.view.width
                    height: 28
                    Accessible.role: Accessible.StaticText
                    Accessible.name: `${modelData.name}: ${modelData.percent}%`

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 16
                        anchors.rightMargin: 16
                        spacing: 10

                        Image {
                            Layout.preferredWidth: 16
                            Layout.preferredHeight: 16
                            // Changes the URL when the icon has been loaded, so that it is requested again
                            source: app.modelData.icon.replace(/\/\d+$/, `/${history.iconRevision}`)
                            sourceSize: Qt.size(16, 16)
                        }

                        PopupText {
                            Layout.fillWidth: true
                            text: app.modelData.name
                        }

                        Rectangle {
                            Layout.preferredWidth: 104
                            implicitHeight: 4
                            radius: 2
                            color: battery.settings.popupDividerColor

                            Rectangle {
                                width: parent.width * app.modelData.percent / 100
                                height: parent.height
                                radius: parent.radius
                                color: battery.settings.activeColor
                            }
                        }

                        PopupText {
                            Layout.preferredWidth: 48
                            horizontalAlignment: Text.AlignRight
                            text: `${app.modelData.percent.toFixed(1)}%`
                            color: battery.settings.popupSecondaryTextColor
                            font: battery.settings.popupSmallFont
                        }
                    }
                }
            }
        }
    }
}
