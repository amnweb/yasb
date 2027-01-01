pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: codexWidget

    component Settings: QtObject {
        required property Theme theme

        // Placeholders: {today}, {week}, {month}, {year}
        property string label: "Codex {today}"
        property string alternateLabel: "Week {week} · Month {month}"
        property string codexHome: ""
        property int scanInterval: 60000
        property bool showModels: true
        property bool showActivity: true
        property string icon: "\ue943"
        property int iconSize: theme.bar.iconFont.pixelSize
        property bool tooltip: true
        property string hotkey: ""
        property int popupWidth: 380
        property string popupAlignment: "center"

        property color textColor: theme.colors.text
        property color accentColor: theme.colors.accent
        property font font
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes

        property color popupColor: theme.popup.background
        property color popupBorderColor: theme.popup.border
        property color popupTextColor: theme.colors.text
        property color popupSecondaryTextColor: theme.colors.textSecondary
        property color popupSecondaryBackgroundColor: theme.colors.backgroundSecondary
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
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: codexWidget.theme
    }

    property bool showAlternate: false

    readonly property string edge: bar.edge
    readonly property var recentDaily: monitor.dailyUsage.slice(-14)
    readonly property real maxDailyTokens: {
        if (!popup.visible)
            return 1
        let peak = 1
        for (const item of recentDaily)
            peak = Math.max(peak, Number(item.tokens ?? 0))
        return peak
    }
    readonly property real maxModelTokens: {
        if (!popup.visible)
            return 1
        let peak = 1
        for (const item of monitor.models)
            peak = Math.max(peak, Number(item.tokens ?? 0))
        return peak
    }

    function formatLabel(template: string): string {
        return template.replace(/\{(today|week|month|year)\}/g, (_, key) => {
            switch (key) {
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
        popup.place(codexWidget, edge, settings.popupGap, settings.popupAlignment)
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
    Accessible.name: qsTr("Codex Usage, %1").arg(formatLabel(settings.label))
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()
    Component.onDestruction: popup.hide()

    readonly property QtObject monitor: codexWidget.bar.context.createService("CodexUsageMonitor", codexWidget)
    Binding { target: codexWidget.monitor; property: "codexHome"; value: codexWidget.settings.codexHome }
    Binding { target: codexWidget.monitor; property: "scanInterval"; value: codexWidget.settings.scanInterval }
    Binding { target: codexWidget.monitor; property: "active"; value: codexWidget.visible && (codexWidget.Window.window?.visible ?? true) }

    Hotkey {
        keys: codexWidget.settings.hotkey
        onActivated: codexWidget.togglePopup()
    }

    Connections {
        target: codexWidget.Window.window

        function onVisibleChanged() {
            if (!codexWidget.Window.window?.visible)
                popup.hide()
        }

        function onXChanged() {
            if (popup.visible)
                codexWidget.placePopup()
        }

        function onYChanged() {
            if (popup.visible)
                codexWidget.placePopup()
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
            visible: codexWidget.settings.icon !== ""
            text: codexWidget.settings.icon
            textFormat: Text.PlainText
            color: codexWidget.settings.textColor
            font.family: codexWidget.settings.iconFont.family
            font.weight: codexWidget.settings.iconFont.weight
            font.variableAxes: codexWidget.settings.iconFont.variableAxes
            font.pixelSize: codexWidget.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && (!codexWidget.bar.vertical || codexWidget.settings.icon === "")
            text: codexWidget.formatLabel(codexWidget.showAlternate ? codexWidget.settings.alternateLabel : codexWidget.settings.label)
            textFormat: Text.PlainText
            color: codexWidget.settings.textColor
            font: codexWidget.settings.font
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
                codexWidget.togglePopup()
            else
                codexWidget.showAlternate = !codexWidget.showAlternate
        }
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: codexWidget.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: qsTr("Today: %1 · 7 Days: %2 · 30 Days: %3")
            .arg(monitor.formatTokens(monitor.todayTokens))
            .arg(monitor.formatTokens(monitor.weekTokens))
            .arg(monitor.formatTokens(monitor.monthTokens))
        x: codexWidget.edge === "left" ? codexWidget.width + 6
            : codexWidget.edge === "right" ? -implicitWidth - 6
            : (codexWidget.width - implicitWidth) / 2
        y: codexWidget.bar.vertical ? (codexWidget.height - implicitHeight) / 2
            : codexWidget.edge === "bottom" ? -implicitHeight - 6 : codexWidget.height + 6
    }

    BackdropPopup {
        id: popup

        anchor: codexWidget
        theme: codexWidget.theme
        font: codexWidget.settings.popupFont
        backdropItem: card
        width: codexWidget.settings.popupWidth
        height: bodyCol.implicitHeight + 32

        Rectangle {
            id: card

            anchors.fill: parent
            radius: codexWidget.settings.popupRadius
            color: codexWidget.settings.popupColor
            border.color: codexWidget.settings.popupBorderColor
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

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Codex Usage")
                        textFormat: Text.PlainText
                        color: codexWidget.settings.popupTextColor
                        font: codexWidget.settings.popupTitleFont
                    }

                    Button {
                        flat: true
                        text: codexWidget.settings.refreshIcon
                        font.family: codexWidget.settings.popupIconFont.family
                        font.pixelSize: codexWidget.settings.popupIconSize
                        onClicked: monitor.refresh()
                    }
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    rowSpacing: 8
                    columnSpacing: 8

                    Repeater {
                        model: [
                            { title: qsTr("Today"), value: monitor.formatTokens(monitor.todayTokens) },
                            { title: qsTr("7 Days"), value: monitor.formatTokens(monitor.weekTokens) },
                            { title: qsTr("30 Days"), value: monitor.formatTokens(monitor.monthTokens) },
                            { title: qsTr("Year"), value: monitor.formatTokens(monitor.yearTokens) },
                        ]

                        delegate: Rectangle {
                            id: tileCard

                            required property var modelData

                            Layout.fillWidth: true
                            implicitHeight: tileCol.implicitHeight + 16
                            radius: 8
                            color: codexWidget.settings.popupCardColor
                            border.color: codexWidget.settings.popupCardBorderColor
                            border.width: 1

                            ColumnLayout {
                                id: tileCol

                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 2

                                Text {
                                    text: tileCard.modelData.title
                                    textFormat: Text.PlainText
                                    color: codexWidget.settings.popupSecondaryTextColor
                                    font: codexWidget.settings.popupSmallFont
                                }

                                Text {
                                    text: tileCard.modelData.value
                                    textFormat: Text.PlainText
                                    color: codexWidget.settings.popupTextColor
                                    font: codexWidget.settings.popupTitleFont
                                }
                            }
                        }
                    }
                }

                Row {
                    visible: codexWidget.settings.showActivity && monitor.dailyUsage.length > 0
                    Layout.fillWidth: true
                    Layout.preferredHeight: 50
                    height: 50
                    spacing: 3

                    Repeater {
                        model: popup.visible ? codexWidget.recentDaily : []

                        delegate: Item {
                            id: dailyBar

                            required property var modelData

                            width: Math.max(4, (bodyCol.width - Math.max(0, codexWidget.recentDaily.length - 1) * 3) / Math.max(1, codexWidget.recentDaily.length))
                            height: 50

                            Rectangle {
                                anchors.bottom: parent.bottom
                                width: parent.width
                                height: Math.max(2, Math.round(50 * Number(dailyBar.modelData.tokens ?? 0) / codexWidget.maxDailyTokens))
                                radius: 2
                                color: codexWidget.settings.accentColor
                            }
                        }
                    }
                }

                ColumnLayout {
                    visible: codexWidget.settings.showModels && monitor.models.length > 0
                    Layout.fillWidth: true
                    spacing: 6

                    Repeater {
                        model: monitor.models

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
                                    color: codexWidget.settings.popupTextColor
                                    font: codexWidget.settings.popupSmallFont
                                }

                                Text {
                                    text: monitor.formatTokens(Number(modelData.tokens ?? 0))
                                    textFormat: Text.PlainText
                                    color: codexWidget.settings.popupSecondaryTextColor
                                    font: codexWidget.settings.popupSmallFont
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: 4
                                radius: 2
                                color: codexWidget.settings.popupSecondaryBackgroundColor

                                Rectangle {
                                    height: parent.height
                                    width: Math.max(4, Math.round(parent.width * Number(modelData.tokens ?? 0) / codexWidget.maxModelTokens))
                                    radius: 2
                                    color: codexWidget.settings.accentColor
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
