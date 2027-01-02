pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: claudeWidget

    component Settings: QtObject {
        required property Theme theme

        // Placeholders: {session}, {today}, {week}, {month}, {year}
        property string label: "Claude {today}"
        property string alternateLabel: "Week {week} · Month {month}"
        property string configDir: ""
        property string defaultPeriod: "today"
        property bool countCacheRead: true
        property string weekStartsOn: "monday"
        property int scanInterval: 120000
        property bool pollStatus: false
        property int statusInterval: 300000
        property bool showStatus: true
        property bool showGraph: true
        property bool showModels: true
        property string icon: "\ue99a"
        property int iconSize: theme.bar.iconFont.pixelSize
        property bool tooltip: true
        property string hotkey: ""
        property int popupWidth: 380
        property string popupAlignment: "center"

        property color textColor: theme.colors.text
        property color accentColor: theme.colors.accent
        property color successColor: theme.colors.success
        property color warningColor: theme.colors.warning
        property color criticalColor: theme.colors.critical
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
        property color popupSecondaryBackgroundColor: theme.colors.backgroundSecondary
        property color popupCardColor: theme.colors.card
        property color popupCardBorderColor: theme.colors.cardBorder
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
        popupTitleFont.pixelSize: 16
        popupTitleFont.weight: 600
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
        property int popupIconSize: 14
        property string refreshIcon: "\ue72c"
        property string pinIcon: "\ue840"
        property string unpinIcon: "\ue77a"
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: claudeWidget.theme
    }

    property bool showAlternate: false
    property string selectedPeriod: settings.defaultPeriod

    readonly property string edge: bar.edge
    readonly property var summary: monitor.summary
    readonly property var totals: summary?.totals ?? ({ session: 0, today: 0, week: 0, month: 0, year: 0 })
    readonly property var periodSeries: summary?.seriesByPeriod?.[selectedPeriod] ?? []
    readonly property var periodModels: summary?.modelsByPeriod?.[selectedPeriod] ?? []
    readonly property int selectedTotal: Number(totals?.[selectedPeriod] ?? 0)
    readonly property real maxSeriesValue: {
        if (!popup.visible)
            return 1
        let peak = 1
        for (const v of periodSeries)
            peak = Math.max(peak, Number(v))
        return peak
    }
    readonly property real maxModelValue: {
        if (!popup.visible)
            return 1
        let peak = 1
        for (const item of periodModels)
            peak = Math.max(peak, Number(item.tokens ?? 0))
        return peak
    }
    readonly property color statusColor: {
        switch (monitor.statusIndicator) {
        case "none":
            return settings.successColor
        case "minor":
            return settings.warningColor
        case "major":
        case "critical":
            return settings.criticalColor
        default:
            return settings.popupTertiaryTextColor
        }
    }

    function formatLabel(template: string): string {
        return template.replace(/\{(session|today|week|month|year)\}/g, (_, key) => {
            switch (key) {
            case "session":
                return monitor.formatTokens(monitor.sessionTokens)
            case "today":
                return monitor.formatTokens(monitor.todayTokens)
            case "week":
                return monitor.formatTokens(monitor.weekTokens)
            case "month":
                return monitor.formatTokens(monitor.monthTokens)
            case "year":
                return monitor.formatTokens(monitor.yearTokens)
            default:
                return ""
            }
        })
    }

    function placePopup() {
        popup.place(claudeWidget, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible)
            popup.close()
        else {
            placePopup()
            popup.open()
        }
    }

    implicitWidth: row.implicitWidth
    implicitHeight: row.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Claude Usage, %1").arg(formatLabel(settings.label))
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()
    Component.onDestruction: popup.hide()

    readonly property QtObject monitor: claudeWidget.bar.context.createService("ClaudeUsageMonitor", claudeWidget)
    Binding { target: claudeWidget.monitor; property: "configDir"; value: claudeWidget.settings.configDir }
    Binding { target: claudeWidget.monitor; property: "scanInterval"; value: claudeWidget.settings.scanInterval }
    Binding { target: claudeWidget.monitor; property: "countCacheRead"; value: claudeWidget.settings.countCacheRead }
    Binding { target: claudeWidget.monitor; property: "weekStartsOn"; value: claudeWidget.settings.weekStartsOn }
    Binding { target: claudeWidget.monitor; property: "pollStatus"; value: claudeWidget.settings.pollStatus }
    Binding { target: claudeWidget.monitor; property: "statusInterval"; value: claudeWidget.settings.statusInterval }
    Binding { target: claudeWidget.monitor; property: "active"; value: claudeWidget.visible && (claudeWidget.Window.window?.visible ?? true) }

    Hotkey {
        keys: claudeWidget.settings.hotkey
        onActivated: claudeWidget.togglePopup()
    }

    Connections {
        target: claudeWidget.Window.window

        function onVisibleChanged() {
            if (!claudeWidget.Window.window?.visible)
                popup.hide()
        }

        function onXChanged() {
            if (popup.visible)
                claudeWidget.placePopup()
        }

        function onYChanged() {
            if (popup.visible)
                claudeWidget.placePopup()
        }
    }

    Row {
        id: row

        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            visible: claudeWidget.settings.icon !== ""
            text: claudeWidget.settings.icon
            textFormat: Text.PlainText
            color: claudeWidget.settings.textColor
            font.family: claudeWidget.settings.iconFont.family
            font.weight: claudeWidget.settings.iconFont.weight
            font.variableAxes: claudeWidget.settings.iconFont.variableAxes
            font.pixelSize: claudeWidget.settings.iconSize
        }

        Rectangle {
            objectName: "statusDot"
            anchors.verticalCenter: parent.verticalCenter
            visible: claudeWidget.settings.showStatus && claudeWidget.settings.pollStatus
            width: 7
            height: 7
            radius: 3.5
            color: claudeWidget.statusColor
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && (!claudeWidget.bar.vertical || claudeWidget.settings.icon === "")
            text: claudeWidget.formatLabel(claudeWidget.showAlternate ? claudeWidget.settings.alternateLabel : claudeWidget.settings.label)
            textFormat: Text.PlainText
            color: claudeWidget.settings.textColor
            font: claudeWidget.settings.font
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
                claudeWidget.togglePopup()
            else
                claudeWidget.showAlternate = !claudeWidget.showAlternate
        }
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: claudeWidget.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: qsTr("Today: %1 · Week: %2 · Month: %3")
            .arg(monitor.formatTokens(monitor.todayTokens))
            .arg(monitor.formatTokens(monitor.weekTokens))
            .arg(monitor.formatTokens(monitor.monthTokens))
        x: claudeWidget.edge === "left" ? claudeWidget.width + 6
            : claudeWidget.edge === "right" ? -implicitWidth - 6
            : (claudeWidget.width - implicitWidth) / 2
        y: claudeWidget.bar.vertical ? (claudeWidget.height - implicitHeight) / 2
            : claudeWidget.edge === "bottom" ? -implicitHeight - 6 : claudeWidget.height + 6
    }

    BackdropPopup {
        id: popup

        anchor: claudeWidget
        theme: claudeWidget.theme
        font: claudeWidget.settings.popupFont
        backdropItem: card
        width: claudeWidget.settings.popupWidth
        height: bodyCol.implicitHeight + 32

        Rectangle {
            id: card

            anchors.fill: parent
            radius: claudeWidget.settings.popupRadius
            color: claudeWidget.settings.popupColor
            border.color: claudeWidget.settings.popupBorderColor
            border.width: 1

            ColumnLayout {
                id: bodyCol

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 16
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Claude Usage")
                        textFormat: Text.PlainText
                        color: claudeWidget.settings.popupTextColor
                        font: claudeWidget.settings.popupTitleFont
                    }

                    Rectangle {
                        visible: claudeWidget.settings.pollStatus
                        Layout.preferredWidth: 8
                        Layout.preferredHeight: 8
                        radius: 4
                        color: claudeWidget.statusColor
                    }

                    Text {
                        visible: claudeWidget.settings.pollStatus && monitor.statusDescription !== ""
                        text: monitor.statusDescription
                        textFormat: Text.PlainText
                        color: claudeWidget.settings.popupSecondaryTextColor
                        font: claudeWidget.settings.popupSmallFont
                    }

                    Button {
                        flat: true
                        text: claudeWidget.settings.refreshIcon
                        font.family: claudeWidget.settings.popupIconFont.family
                        font.pixelSize: claudeWidget.settings.popupIconSize
                        onClicked: monitor.refresh()
                    }

                    Button {
                        flat: true
                        text: popup.pinned ? claudeWidget.settings.unpinIcon : claudeWidget.settings.pinIcon
                        font.family: claudeWidget.settings.popupIconFont.family
                        font.pixelSize: claudeWidget.settings.popupIconSize
                        onClicked: popup.pinned = !popup.pinned
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 4

                    Repeater {
                        model: [
                            { id: "session", name: qsTr("Session") },
                            { id: "today", name: qsTr("Today") },
                            { id: "week", name: qsTr("Week") },
                            { id: "month", name: qsTr("Month") },
                            { id: "year", name: qsTr("Year") },
                        ]

                        delegate: Rectangle {
                            id: periodTab

                            required property var modelData
                            readonly property bool activeTab: claudeWidget.selectedPeriod === modelData.id

                            Layout.fillWidth: true
                            implicitHeight: 28
                            radius: 6
                            color: activeTab ? claudeWidget.settings.accentColor : claudeWidget.settings.popupSecondaryBackgroundColor

                            Text {
                                anchors.centerIn: parent
                                text: periodTab.modelData.name
                                textFormat: Text.PlainText
                                color: periodTab.activeTab ? claudeWidget.theme.colors.textOnAccent : claudeWidget.settings.popupTextColor
                                font: claudeWidget.settings.popupSmallFont
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: claudeWidget.selectedPeriod = periodTab.modelData.id
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: totalRow.implicitHeight + 20
                    radius: 8
                    color: claudeWidget.settings.popupCardColor
                    border.color: claudeWidget.settings.popupCardBorderColor
                    border.width: 1

                    RowLayout {
                        id: totalRow

                        anchors.fill: parent
                        anchors.margins: 10

                        Text {
                            Layout.fillWidth: true
                            text: qsTr("Tokens")
                            textFormat: Text.PlainText
                            color: claudeWidget.settings.popupSecondaryTextColor
                            font: claudeWidget.settings.popupFont
                        }

                        Text {
                            text: monitor.formatTokens(claudeWidget.selectedTotal)
                            textFormat: Text.PlainText
                            color: claudeWidget.settings.popupTextColor
                            font: claudeWidget.settings.popupTitleFont
                        }
                    }
                }

                Row {
                    visible: claudeWidget.settings.showGraph && claudeWidget.periodSeries.length > 0
                    Layout.fillWidth: true
                    Layout.preferredHeight: 54
                    spacing: 2

                    Repeater {
                        model: popup.visible ? claudeWidget.periodSeries : []

                        delegate: Item {
                            id: seriesBar

                            required property var modelData

                            width: Math.max(2, (bodyCol.width - Math.max(0, claudeWidget.periodSeries.length - 1) * 2) / Math.max(1, claudeWidget.periodSeries.length))
                            height: 54

                            Rectangle {
                                anchors.bottom: parent.bottom
                                width: parent.width
                                height: Math.max(2, Math.round(54 * Number(seriesBar.modelData) / claudeWidget.maxSeriesValue))
                                radius: 2
                                color: claudeWidget.settings.accentColor
                            }
                        }
                    }
                }

                ColumnLayout {
                    visible: claudeWidget.settings.showModels && claudeWidget.periodModels.length > 0
                    Layout.fillWidth: true
                    spacing: 6

                    Repeater {
                        model: claudeWidget.periodModels.slice(0, 5)

                        delegate: ColumnLayout {
                            required property var modelData

                            Layout.fillWidth: true
                            spacing: 2

                            RowLayout {
                                Layout.fillWidth: true

                                Text {
                                    Layout.fillWidth: true
                                    text: String(modelData.name ?? "")
                                    textFormat: Text.PlainText
                                    elide: Text.ElideRight
                                    color: claudeWidget.settings.popupTextColor
                                    font: claudeWidget.settings.popupSmallFont
                                }

                                Text {
                                    text: monitor.formatTokens(Number(modelData.tokens ?? 0))
                                    textFormat: Text.PlainText
                                    color: claudeWidget.settings.popupSecondaryTextColor
                                    font: claudeWidget.settings.popupSmallFont
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: 4
                                radius: 2
                                color: claudeWidget.settings.popupSecondaryBackgroundColor

                                Rectangle {
                                    height: parent.height
                                    width: Math.max(4, Math.round(parent.width * Number(modelData.tokens ?? 0) / claudeWidget.maxModelValue))
                                    radius: 2
                                    color: claudeWidget.settings.accentColor
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
