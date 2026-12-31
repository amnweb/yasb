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
    id: disk

    component PopupIcons: QtObject {
        property string disk
        property string usb
        property string sdCard
    }

    component Meter: Rectangle {
        property real percent: 0
        property color usedColor

        radius: height / 2

        Rectangle {
            width: Math.max(height, parent.width * parent.percent / 100)
            height: parent.height
            radius: parent.radius
            color: parent.usedColor
        }
    }

    component SpeedLine: Shape {
        id: speedLine

        property string line
        property color lineColor

        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeWidth: -1
            fillGradient: LinearGradient {
                y2: speedLine.height

                GradientStop {
                    position: 0
                    color: Qt.alpha(speedLine.lineColor, 100 / 255)
                }

                GradientStop {
                    position: 1
                    color: Qt.alpha(speedLine.lineColor, 10 / 255)
                }
            }

            PathSvg {
                path: speedLine.line ? `M 0 ${speedLine.height} L ${speedLine.line.slice(2)} L ${speedLine.width} ${speedLine.height} Z` : ""
            }
        }

        ShapePath {
            fillColor: "transparent"
            strokeColor: speedLine.lineColor
            strokeWidth: 2
            capStyle: ShapePath.FlatCap
            joinStyle: ShapePath.BevelJoin

            PathSvg {
                path: speedLine.line
            }
        }
    }

    // A value of the main drive with its name
    component MainFact: Column {
        id: fact

        property string label
        property string value
        property color valueColor: disk.settings.popupTextColor
        // Unknown values keep their space, so that the popup has the same size for all drives
        property bool known: true

        opacity: known ? 1 : 0
        width: (parent?.width ?? 0) / 4
        spacing: 2

        Text {
            text: fact.label
            color: disk.settings.popupTertiaryTextColor
            font: disk.settings.popupSmallFont
        }

        Text {
            text: fact.value
            color: fact.valueColor
            font: disk.settings.popupFont
        }
    }

    // The legend for a line of the graph
    component Speed: Row {
        id: speed

        property string label
        property string value
        property color dotColor

        spacing: 6

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 6
            height: 6
            radius: 3
            color: speed.dotColor
        }

        Text {
            text: speed.label
            color: disk.settings.popupTertiaryTextColor
            font: disk.settings.popupSmallFont
        }

        Text {
            text: speed.value
            color: disk.settings.popupTextColor
            font: disk.settings.popupSmallFont
        }
    }

    component DriveIcon: Text {
        property var drive: null

        Layout.preferredWidth: disk.settings.driveIconSize
        horizontalAlignment: Text.AlignHCenter
        text: disk.driveIcon(drive?.type ?? "")
        color: disk.settings.popupTextColor
        font.family: disk.settings.popupIconFont.family
        font.weight: disk.settings.popupIconFont.weight
        font.variableAxes: disk.settings.popupIconFont.variableAxes
        font.pixelSize: disk.settings.driveIconSize
    }

    component Settings: QtObject {
        required property Theme theme

        // The drive shown on the bar and at the top of the popup
        property string drive: "C"
        // Placeholders: {letter} {name} {model} {type}. {percent}: used space in %. {used} {free} {total}: sizes such
        // as 8.0G. {written}: total amount written to the disk. {read} {write}: speeds such as 1.5M. {temperature} in
        // °C. {health} in %. {power_on}: total operating time in days, for example 503d. If {written}, {temperature},
        // {health} or {power_on} is unknown, it is shown as ?. Add :.0f to set the number of decimal places, for
        // example {percent:.0f}. Right-click switches to the alternative label.
        property string label: "{percent:.0f}%"
        property string alternateLabel: "{used}/{total}"
        property int updateInterval: 2000
        // Drives that are not shown in the popup, for example ["D"]
        property list<string> hiddenDrives: []
        // If more space than this is used, the text has the color fullColor
        property int fullThreshold: 90
        // Icon before the text, using iconFont and the text color. Leave it empty for no icon.
        property string icon: "\ueda2"
        property int iconSize: theme.bar.iconFont.pixelSize
        property int popupWidth: 344
        // Alignment of the popup with the widget: left, center or right. On a vertical bar: top, center or bottom.
        property string popupAlignment: "center"
        // If the list of drives is higher than this, it can be scrolled
        property int maxListHeight: 300

        // Text on the bar. By default it uses the color of the theme and the font of the bar. Properties set in font
        // override the bar's font.
        property color textColor: theme.colors.text
        property font font
        // Icons use the icon font of the theme. Properties set here override it.
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
        property color usageColor: theme.colors.accent
        // Colors of the read and write speed in the graph
        property color readColor: theme.dark ? "#62a8ff" : "#1269d8"
        property color writeColor: theme.dark ? "#b39aff" : "#8457ce"
        // Show grid lines behind the graph
        property bool graphGrid: true
        property color fullColor: theme.colors.critical
        // Used if the temperature reaches the limit of the disk
        property color hotColor: theme.colors.warning
        // The popup. Defaults to the colors of the theme.
        property color popupColor: theme.popup.background
        property color popupBorderColor: theme.popup.border
        property color popupTextColor: theme.colors.text
        property color popupSecondaryTextColor: theme.colors.textSecondary
        property color popupTertiaryTextColor: theme.colors.textTertiary
        property color popupDividerColor: theme.colors.divider
        property color popupHoverColor: theme.colors.hover
        // Background of the selected drive in the list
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
        // Font of the free space of the main drive
        property font popupFreeFont
        popupFreeFont.family: theme.popup.font.family
        popupFreeFont.pixelSize: 20
        popupFreeFont.weight: 600
        readonly property PopupIcons popupIcons: PopupIcons {
            disk: "\ueda2"
            usb: "\ue88e"
            sdCard: "\ue7f1"
        }
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
        property int driveIconSize: 20
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: disk.theme
    }

    property bool showAlternate: false

    readonly property string edge: bar.edge
    readonly property var drive: monitor.drives.find(drive => drive.letter === settings.drive.charAt(0).toUpperCase()) ?? null
    readonly property var shownDrives: monitor.drives.filter(drive => !settings.hiddenDrives.some(hidden => hidden.charAt(0).toUpperCase() === drive.letter))
    // The drive selected with the mouse wheel. It is reset when the popup closes.
    property string picked: ""
    property real wheelTurn: 0
    readonly property var mainDrive: shownDrives.find(shown => shown.letter === picked)
        ?? shownDrives.find(shown => shown.letter === drive?.letter) ?? shownDrives[0] ?? null
    readonly property string text: drive ? format(showAlternate ? settings.alternateLabel : settings.label, drive) : ""

    // The last 60 speeds of all drives, and those of the main drive
    property var readings: []
    readonly property var speeds: readings.map(drives => drives.find(drive => drive.letter === mainDrive?.letter)).filter(drive => drive)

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

    function size(bytes: real, decimals: int, separator: string, unitEnd: string): string {
        const units = ["", "K", "M", "G", "T", "P"]
        let index = 0
        while (index < units.length - 1 && bytes >= 1024) {
            bytes /= 1024
            ++index
        }
        return `${bytes.toFixed(index ? decimals : 0)}${separator}${units[index]}${index ? unitEnd : "B"}`
    }

    function popupSize(bytes: real): string {
        const text = size(bytes, 1, " ", "B")
        return parseFloat(text) >= 100 ? size(bytes, 0, " ", "B") : text
    }

    function format(template: string, drive: var): string {
        return template.replace(/\{(\w+)(?::\.(\d+)f)?\}/g, (match, name, decimals) => {
            const value = drive[name]
            const places = decimals === undefined ? 1 : Number(decimals)
            if (["used", "free", "total", "read", "write"].includes(name))
                return size(value, places, "", "")
            if (name === "written")
                return value < 0 ? "?" : size(value, places, "", "")
            if (name === "power_on")
                return value < 0 ? "?" : `${(value / 24).toFixed(decimals ?? 0)}d`
            if (name === "temperature" || name === "health")
                return value < 0 ? "?" : String(value)
            if (name === "percent")
                return decimals === undefined ? String(value) : value.toFixed(places)
            return ["letter", "name", "model", "type"].includes(name) ? value : match
        })
    }

    function driveName(drive: var): string {
        const unnamed = drive.type === "USB" ? qsTr("USB drive") : drive.type === "SD" ? qsTr("SD card") : qsTr("Local disk")
        return `${drive.name || unnamed} (${drive.letter}:)`
    }

    function driveIcon(type: string): string {
        const icons = settings.popupIcons
        return type === "USB" ? icons.usb : type === "SD" ? icons.sdCard : icons.disk
    }

    function isHot(drive: var): bool {
        return drive.temperature_limit >= 0 && drive.temperature >= drive.temperature_limit
    }

    function usedColor(percent: real, normal: color): color {
        return percent >= settings.fullThreshold ? settings.fullColor : normal
    }

    function openDrive(drive: var) {
        if (!drive)
            return
        popup.close()
        Qt.openUrlExternally(`file:///${drive.letter}:/`)
    }

    function placePopup() {
        popup.place(disk, edge, settings.popupGap, settings.popupAlignment)
    }

    // A notch of the mouse wheel is 120. Touchpads send smaller values.
    function turn(delta: real) {
        wheelTurn += delta
        const steps = Math.trunc(wheelTurn / 120)
        if (steps === 0 || shownDrives.length === 0)
            return
        wheelTurn -= steps * 120
        const at = shownDrives.findIndex(shown => shown.letter === mainDrive?.letter)
        const count = shownDrives.length
        picked = shownDrives[((at - steps) % count + count) % count].letter
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
            return
        }
        placePopup()
        popup.open()
    }

    implicitWidth: row.implicitWidth
    implicitHeight: row.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Disks")
    Accessible.description: text
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()

    Component.onDestruction: popup.hide()

    DiskMonitor {
        id: monitor

        updateInterval: disk.settings.updateInterval
        // Create a copy, because the original list changes with the next reading
        onDrivesChanged: disk.readings = [...disk.readings, monitor.drives.map(drive => ({ letter: drive.letter, read: drive.read, write: drive.write }))].slice(-60)
    }

    Connections {
        target: disk.Window.window

        function onVisibleChanged() {
            if (!disk.Window.window?.visible)
                popup.hide()
        }

        function onXChanged() {
            if (popup.visible)
                disk.placePopup()
        }

        function onYChanged() {
            if (popup.visible)
                disk.placePopup()
        }
    }

    Connections {
        target: popup

        function onHeightChanged() {
            if (popup.visible)
                disk.placePopup()
        }
    }

    Row {
        id: row

        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 4

        Text {
            anchors.verticalCenter: parent.verticalCenter
            visible: disk.settings.icon !== ""
            text: disk.settings.icon
            color: disk.settings.textColor
            font.family: disk.settings.iconFont.family
            font.weight: disk.settings.iconFont.weight
            font.variableAxes: disk.settings.iconFont.variableAxes
            font.pixelSize: disk.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && (!disk.bar.vertical || disk.settings.icon === "")
            text: disk.text
            textFormat: Text.PlainText
            color: disk.usedColor(disk.drive?.percent ?? 0, disk.settings.textColor)
            font: disk.settings.font
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        onClicked: mouse => {
            if (mouse.button === Qt.LeftButton)
                disk.togglePopup()
            else
                disk.showAlternate = !disk.showAlternate
        }
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        objectName: "popup"
        title: "Disk"
        width: disk.settings.popupWidth
        height: popupContent.implicitHeight
        anchor: disk
        font: disk.settings.popupFont
        theme: disk.theme
        backdropItem: surface
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: disk.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: disk.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (visible)
                return
            reveal = 0
            disk.picked = ""
            disk.wheelTurn = 0
        }

        Rectangle {
            id: surface

            anchors.fill: parent
            radius: disk.settings.popupRadius
            color: disk.settings.popupColor
            border.width: 1
            border.color: disk.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: disk.edge === "bottom" ? Item.Bottom : disk.edge === "left" ? Item.Left
                : disk.edge === "right" ? Item.Right : Item.Top

            ColumnLayout {
                id: popupContent

                width: parent.width
                spacing: 0

                Text {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.topMargin: 12
                    Layout.bottomMargin: 10
                    text: qsTr("Disks")
                    font: disk.settings.popupTitleFont
                    color: disk.settings.popupTextColor
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: disk.settings.popupDividerColor
                }

                Text {
                    objectName: "placeholder"
                    Layout.fillWidth: true
                    Layout.margins: 24
                    visible: disk.shownDrives.length === 0
                    text: qsTr("No drives")
                    horizontalAlignment: Text.AlignHCenter
                    color: disk.settings.popupTertiaryTextColor
                    font: disk.settings.popupFont
                }

                Rectangle {
                    id: main

                    readonly property var drive: disk.mainDrive
                    readonly property real percent: drive?.percent ?? 0

                    Layout.fillWidth: true
                    Layout.margins: 6
                    implicitHeight: mainContent.implicitHeight + 18
                    visible: drive !== null
                    radius: 4
                    color: mainArea.containsMouse ? disk.settings.popupHoverColor : "transparent"
                    Accessible.role: Accessible.Button
                    Accessible.name: `${mainName.text}, ${free.text} ${total.text}`
                    Accessible.onPressAction: disk.openDrive(main.drive)

                    ColumnLayout {
                        id: mainContent

                        x: 10
                        y: 8
                        width: parent.width - 20
                        spacing: 10

                        RowLayout {
                            spacing: 12

                            DriveIcon {
                                drive: main.drive
                            }

                            Text {
                                id: mainName

                                objectName: "mainName"
                                Layout.fillWidth: true
                                text: main.drive ? disk.driveName(main.drive) : ""
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: disk.settings.popupTextColor
                                font: disk.settings.popupFont
                            }

                            Text {
                                objectName: "mainPercent"
                                text: `${Math.round(main.percent)}%`
                                color: disk.usedColor(main.percent, disk.settings.popupSecondaryTextColor)
                                font: disk.settings.popupFont
                            }
                        }

                        RowLayout {
                            spacing: 6

                            Text {
                                id: free

                                objectName: "mainFree"
                                text: disk.popupSize(main.drive?.free ?? 0)
                                color: disk.usedColor(main.percent, disk.settings.popupTextColor)
                                font: disk.settings.popupFreeFont
                            }

                            Text {
                                id: total

                                text: qsTr("free of %1").arg(disk.popupSize(main.drive?.total ?? 0))
                                color: disk.settings.popupSecondaryTextColor
                                font: disk.settings.popupSmallFont
                            }
                        }

                        Meter {
                            Layout.fillWidth: true
                            implicitHeight: 6
                            color: disk.settings.popupDividerColor
                            percent: main.percent
                            usedColor: disk.usedColor(main.percent, disk.settings.usageColor)
                        }

                        Row {
                            Layout.topMargin: 6
                            spacing: 20

                            Speed {
                                label: qsTr("Read")
                                dotColor: disk.settings.readColor
                                value: `${disk.popupSize(main.drive?.read ?? 0)}/s`
                            }

                            Speed {
                                label: qsTr("Write")
                                dotColor: disk.settings.writeColor
                                value: `${disk.popupSize(main.drive?.write ?? 0)}/s`
                            }
                        }

                        Item {
                            id: graph

                            // At least 1 MB/s, so that small background writes don't fill the graph
                            readonly property real peak: Math.max(1024 * 1024, ...disk.speeds.map(speed => Math.max(speed.read, speed.write)))
                            readonly property string grid: {
                                if (!disk.settings.graphGrid || width <= 0 || height <= 0)
                                    return ""
                                const lines = [`M 0 0.5 L ${width} 0.5`, `M 0.5 0 L 0.5 ${height}`]
                                for (let y = height - 0.5; y > 0; y -= 16)
                                    lines.push(`M 0 ${y} L ${width} ${y}`)
                                for (let x = width - 0.5; x > 0; x -= 16)
                                    lines.push(`M ${x} 0 L ${x} ${height}`)
                                return lines.join(" ")
                            }

                            function line(key: string): string {
                                return popup.visible ? disk.spline(disk.speeds.map((speed, index) => Qt.point(
                                    index * width / Math.max(1, disk.speeds.length - 1),
                                    1 + (height - 2) * (1 - speed[key] / peak)))) : ""
                            }

                            objectName: "graph"
                            Layout.fillWidth: true
                            implicitHeight: 48

                            Shape {
                                anchors.fill: parent
                                visible: graph.grid !== ""

                                ShapePath {
                                    fillColor: "transparent"
                                    strokeColor: Qt.alpha(disk.settings.popupTextColor, 0.05)
                                    strokeWidth: 1

                                    PathSvg {
                                        path: graph.grid
                                    }
                                }
                            }

                            SpeedLine {
                                objectName: "writeLine"
                                line: graph.line("write")
                                lineColor: disk.settings.writeColor
                            }

                            SpeedLine {
                                objectName: "readLine"
                                line: graph.line("read")
                                lineColor: disk.settings.readColor
                            }
                        }

                        Row {
                            Layout.fillWidth: true

                            MainFact {
                                objectName: "mainTemperature"
                                known: (main.drive?.temperature ?? -1) >= 0
                                label: qsTr("Temperature")
                                value: `${main.drive?.temperature ?? 0}°C`
                                valueColor: main.drive && disk.isHot(main.drive) ? disk.settings.hotColor : disk.settings.popupTextColor
                            }

                            MainFact {
                                objectName: "mainHealth"
                                known: (main.drive?.health ?? -1) >= 0
                                label: qsTr("Health")
                                value: `${main.drive?.health ?? 0}%`
                            }

                            MainFact {
                                objectName: "mainWritten"
                                known: (main.drive?.written ?? -1) >= 0
                                label: qsTr("Written")
                                value: disk.popupSize(main.drive?.written ?? 0)
                            }

                            MainFact {
                                objectName: "mainPowerOn"
                                known: (main.drive?.power_on ?? -1) >= 0
                                label: qsTr("Power on")
                                value: qsTr("%1 days").arg(Math.round((main.drive?.power_on ?? 0) / 24))
                            }
                        }
                    }

                    MouseArea {
                        id: mainArea

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: disk.openDrive(main.drive)
                        onWheel: wheel => disk.turn(wheel.angleDelta.y)
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    visible: list.visible
                    color: disk.settings.popupDividerColor
                }

                Flickable {
                    id: list

                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(contentHeight, disk.settings.maxListHeight)
                    Layout.margins: 6
                    visible: disk.shownDrives.length > 1
                    clip: true
                    contentHeight: rows.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}

                    Column {
                        id: rows

                        width: list.width

                        Repeater {
                            objectName: "drives"
                            model: disk.shownDrives.length

                            delegate: Rectangle {
                                id: entry

                                required property int index
                                // Can be null for a short time when a drive is removed
                                readonly property var drive: disk.shownDrives[index] ?? null
                                readonly property real percent: drive?.percent ?? 0
                                readonly property bool current: drive !== null && drive.letter === disk.mainDrive?.letter

                                width: parent?.width ?? 0
                                implicitHeight: 36
                                radius: 4
                                color: current ? disk.settings.popupSelectedColor
                                    : area.containsMouse ? disk.settings.popupHoverColor : "transparent"
                                Accessible.role: Accessible.Button
                                Accessible.name: `${name.text}, ${space.text}`
                                Accessible.onPressAction: disk.openDrive(entry.drive)

                                Rectangle {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 3
                                    height: 16
                                    radius: 1.5
                                    visible: entry.current
                                    color: disk.settings.usageColor
                                }

                                RowLayout {
                                    x: 10
                                    width: parent.width - 20
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 12

                                    DriveIcon {
                                        objectName: "icon"
                                        drive: entry.drive
                                    }

                                    Text {
                                        id: name

                                        objectName: "name"
                                        Layout.fillWidth: true
                                        text: entry.drive ? disk.driveName(entry.drive) : ""
                                        textFormat: Text.PlainText
                                        elide: Text.ElideRight
                                        color: disk.settings.popupTextColor
                                        font: disk.settings.popupFont
                                    }

                                    Meter {
                                        implicitWidth: 72
                                        implicitHeight: 4
                                        color: disk.settings.popupDividerColor
                                        percent: entry.percent
                                        usedColor: disk.usedColor(entry.percent, disk.settings.usageColor)
                                    }

                                    Text {
                                        id: space

                                        objectName: "space"
                                        Layout.preferredWidth: 72
                                        horizontalAlignment: Text.AlignRight
                                        text: qsTr("%1 free").arg(disk.popupSize(entry.drive?.free ?? 0))
                                        color: disk.usedColor(entry.percent, disk.settings.popupSecondaryTextColor)
                                        font: disk.settings.popupSmallFont
                                    }
                                }

                                MouseArea {
                                    id: area

                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: disk.openDrive(entry.drive)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
