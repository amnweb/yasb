pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: diskHealthWidget

    component Settings: QtObject {
        required property Theme theme

        property string icon: "\ueda2"
        property int iconSize: theme.bar.iconFont.pixelSize
        property list<string> drives: []
        property bool useFahrenheit: false
        property int warnTempC: 55
        property int updateInterval: 10000
        property bool tooltip: true
        property string hotkey: ""
        property int popupWidth: 340
        property string popupAlignment: "center"
        property int maxListHeight: 360
        property color okColor: theme.colors.text
        property color warnColor: theme.colors.critical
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
        property color popupHoverColor: theme.colors.hover
        property real popupRadius: theme.popup.radius
        property real popupGap: theme.popup.gap
        property int popupOpenDuration: theme.popup.openDuration
        property int popupCloseDuration: theme.popup.closeDuration
        property font popupFont
        popupFont.family: theme.popup.font.family
        popupFont.pixelSize: 13
        property font popupSmallFont
        popupSmallFont.family: theme.popup.font.family
        popupSmallFont.pixelSize: 12
        property font popupTitleFont
        popupTitleFont.family: theme.popup.font.family
        popupTitleFont.pixelSize: 15
        popupTitleFont.weight: 600
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: diskHealthWidget.theme
    }

    readonly property string edge: bar.edge

    readonly property var filteredDrives: {
        const all = monitor.drives ?? []
        if (!settings.drives || settings.drives.length === 0)
            return all
        const wanted = {}
        for (let i = 0; i < settings.drives.length; i++)
            wanted[String(settings.drives[i]).toUpperCase().replace(/[:\\]/g, "")] = true
        return all.filter(d => wanted[String(d.letter ?? "").toUpperCase().replace(/[:\\]/g, "")])
    }

    readonly property int maxTempC: {
        let maxT = -1
        for (let i = 0; i < filteredDrives.length; i++) {
            const t = Number(filteredDrives[i].temperature ?? -1)
            if (t > maxT)
                maxT = t
        }
        return maxT
    }

    readonly property int minHealth: {
        let minH = 101
        for (let i = 0; i < filteredDrives.length; i++) {
            const h = Number(filteredDrives[i].health ?? -1)
            if (h >= 0 && h < minH)
                minH = h
        }
        return minH <= 100 ? minH : -1
    }

    readonly property bool hasWarning:
        (maxTempC >= 0 && maxTempC >= settings.warnTempC)
        || (minHealth >= 0 && minHealth < 80)

    readonly property string summaryText: {
        const parts = []
        if (maxTempC >= 0)
            parts.push(formatTemp(maxTempC))
        if (minHealth >= 0)
            parts.push(minHealth + "%")
        return parts.join(" ") || "--"
    }

    readonly property string description: {
        if (filteredDrives.length === 0)
            return qsTr("Disk health unavailable")
        const lines = []
        for (let i = 0; i < filteredDrives.length; i++) {
            const d = filteredDrives[i]
            const parts = [String(d.letter ?? "") + ":"]
            if (Number(d.temperature ?? -1) >= 0)
                parts.push(formatTemp(Number(d.temperature)))
            if (Number(d.health ?? -1) >= 0)
                parts.push(qsTr("Health %1%").arg(d.health))
            lines.push(parts.join(" "))
        }
        return lines.join(" | ")
    }

    function formatTemp(tempC: real): string {
        if (tempC < 0)
            return "--"
        if (settings.useFahrenheit)
            return Math.round(tempC * 9 / 5 + 32) + "\u00b0F"
        return Math.round(tempC) + "\u00b0C"
    }

    function formatBytes(bytes: real): string {
        if (!bytes || bytes < 0)
            return "--"
        const units = ["B", "KB", "MB", "GB", "TB"]
        let value = bytes
        let idx = 0
        while (value >= 1024 && idx < units.length - 1) {
            value /= 1024
            idx++
        }
        return value.toFixed(value >= 10 || idx === 0 ? 0 : 1) + " " + units[idx]
    }

    function placePopup() {
        popup.place(diskHealthWidget, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
        } else {
            placePopup()
            popup.open()
        }
    }

    implicitWidth: barRow.implicitWidth
    implicitHeight: barRow.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: description
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()
    Component.onDestruction: popup.hide()

    DiskMonitor {
        id: monitor
        updateInterval: diskHealthWidget.settings.updateInterval
    }

    Hotkey {
        keys: diskHealthWidget.settings.hotkey
        onActivated: diskHealthWidget.togglePopup()
    }

    Connections {
        target: diskHealthWidget.Window.window
        function onVisibleChanged() {
            if (!diskHealthWidget.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) diskHealthWidget.placePopup() }
        function onYChanged() { if (popup.visible) diskHealthWidget.placePopup() }
    }

    Row {
        id: barRow
        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            text: diskHealthWidget.settings.icon
            textFormat: Text.PlainText
            color: diskHealthWidget.hasWarning ? diskHealthWidget.settings.warnColor : diskHealthWidget.settings.okColor
            font.family: diskHealthWidget.settings.iconFont.family
            font.weight: diskHealthWidget.settings.iconFont.weight
            font.variableAxes: diskHealthWidget.settings.iconFont.variableAxes
            font.pixelSize: diskHealthWidget.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: !diskHealthWidget.bar.vertical
            text: diskHealthWidget.summaryText
            textFormat: Text.PlainText
            color: diskHealthWidget.hasWarning ? diskHealthWidget.settings.warnColor : diskHealthWidget.settings.okColor
            font: diskHealthWidget.settings.font
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: diskHealthWidget.togglePopup()
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: diskHealthWidget.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: diskHealthWidget.description
        x: diskHealthWidget.edge === "left" ? diskHealthWidget.width + 6
            : diskHealthWidget.edge === "right" ? -implicitWidth - 6
            : (diskHealthWidget.width - implicitWidth) / 2
        y: diskHealthWidget.bar.vertical ? (diskHealthWidget.height - implicitHeight) / 2
            : diskHealthWidget.edge === "bottom" ? -implicitHeight - 6
            : diskHealthWidget.height + 6
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        objectName: "popup"
        title: qsTr("Disk Health")
        anchor: diskHealthWidget
        font: diskHealthWidget.settings.popupFont
        theme: diskHealthWidget.theme
        backdropItem: panel
        width: Math.min(Math.max(260, diskHealthWidget.settings.popupWidth), diskHealthWidget.Screen.width - 32)
        height: Math.min(popupContent.implicitHeight, diskHealthWidget.Screen.desktopAvailableHeight - 40)
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: diskHealthWidget.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: diskHealthWidget.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }
        onHeightChanged: { if (visible) diskHealthWidget.placePopup() }
        onWidthChanged: { if (visible) diskHealthWidget.placePopup() }

        Rectangle {
            id: panel
            anchors.fill: parent
            radius: diskHealthWidget.settings.popupRadius
            color: diskHealthWidget.settings.popupColor
            border.width: 1
            border.color: diskHealthWidget.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: diskHealthWidget.edge === "bottom" ? Item.Bottom
                : diskHealthWidget.edge === "left" ? Item.Left
                : diskHealthWidget.edge === "right" ? Item.Right : Item.Top

            ColumnLayout {
                id: popupContent
                width: parent.width
                spacing: 0

                Text {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.topMargin: 12
                    Layout.bottomMargin: 8
                    text: qsTr("Disk Health")
                    textFormat: Text.PlainText
                    color: diskHealthWidget.settings.popupTextColor
                    font: diskHealthWidget.settings.popupTitleFont
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: diskHealthWidget.settings.popupDividerColor
                }

                Text {
                    Layout.fillWidth: true
                    Layout.margins: 16
                    visible: driveListView.count === 0
                    text: qsTr("No drives reported.")
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: diskHealthWidget.settings.popupSecondaryTextColor
                    font: diskHealthWidget.settings.popupSmallFont
                }

                ListView {
                    id: driveListView
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(contentHeight, diskHealthWidget.settings.maxListHeight)
                    visible: count > 0
                    clip: true
                    reuseItems: true
                    topMargin: 4
                    bottomMargin: 8
                    model: diskHealthWidget.filteredDrives
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}

                    delegate: Item {
                        id: driveRow
                        required property var modelData
                        required property int index

                        readonly property int tempC: Number(modelData?.temperature ?? -1)
                        readonly property int healthPct: Number(modelData?.health ?? -1)
                        readonly property int powerHours: Number(modelData?.power_on ?? -1)
                        readonly property real writtenBytes: Number(modelData?.written ?? -1)
                        readonly property bool isWarn:
                            (tempC >= 0 && tempC >= diskHealthWidget.settings.warnTempC)
                            || (healthPct >= 0 && healthPct < 80)

                        width: driveListView.width
                        implicitHeight: rowCol.implicitHeight + 16

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 16
                            anchors.rightMargin: 16
                            height: 1
                            visible: driveRow.index > 0
                            color: diskHealthWidget.settings.popupDividerColor
                        }

                        ColumnLayout {
                            id: rowCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 16
                            anchors.rightMargin: 16
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 2

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Text {
                                    Layout.fillWidth: true
                                    text: {
                                        const letter = String(driveRow.modelData?.letter ?? "")
                                        const name = String(driveRow.modelData?.name ?? "")
                                        return name !== "" ? letter + ": " + name : letter + ":"
                                    }
                                    textFormat: Text.PlainText
                                    elide: Text.ElideRight
                                    color: diskHealthWidget.settings.popupTextColor
                                    font: diskHealthWidget.settings.popupFont
                                }

                                Text {
                                    visible: driveRow.tempC >= 0
                                    text: diskHealthWidget.formatTemp(driveRow.tempC)
                                    textFormat: Text.PlainText
                                    color: driveRow.tempC >= diskHealthWidget.settings.warnTempC
                                        ? diskHealthWidget.settings.warnColor
                                        : diskHealthWidget.settings.popupTextColor
                                    font: diskHealthWidget.settings.popupFont
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                visible: String(driveRow.modelData?.model ?? "") !== ""
                                text: {
                                    const m = String(driveRow.modelData?.model ?? "")
                                    const t = String(driveRow.modelData?.type ?? "")
                                    return t !== "" ? m + " (" + t + ")" : m
                                }
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: diskHealthWidget.settings.popupSecondaryTextColor
                                font: diskHealthWidget.settings.popupSmallFont
                            }

                            Text {
                                Layout.fillWidth: true
                                text: {
                                    const parts = []
                                    if (driveRow.healthPct >= 0) {
                                        parts.push(qsTr("Health %1%").arg(driveRow.healthPct))
                                        parts.push(qsTr("Wear %1%").arg(Math.max(0, 100 - driveRow.healthPct)))
                                    }
                                    if (driveRow.writtenBytes >= 0)
                                        parts.push(qsTr("Written %1").arg(diskHealthWidget.formatBytes(driveRow.writtenBytes)))
                                    if (driveRow.powerHours >= 0)
                                        parts.push(qsTr("%1h on").arg(driveRow.powerHours))
                                    if (parts.length === 0)
                                        parts.push(qsTr("%1 / %2").arg(
                                            diskHealthWidget.formatBytes(driveRow.modelData?.used ?? 0),
                                            diskHealthWidget.formatBytes(driveRow.modelData?.total ?? 0)
                                        ))
                                    return parts.join(" \u2022 ")
                                }
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                color: driveRow.isWarn
                                    ? diskHealthWidget.settings.warnColor
                                    : diskHealthWidget.settings.popupSecondaryTextColor
                                font: diskHealthWidget.settings.popupSmallFont
                            }
                        }
                    }
                }
            }
        }
    }
}
