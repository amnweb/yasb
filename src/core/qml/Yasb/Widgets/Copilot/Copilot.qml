pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: copilotWidget

    component Settings: QtObject {
        required property Theme theme

        // Placeholders: {icon}, {used}, {allowance}, {percent}, {cost}
        property string label: "{icon}"
        property string alternateLabel: "{used}/{allowance}"
        property string token: ""
        property string plan: "pro"
        property int updateInterval: 3600000
        property bool includeChart: true
        property int warningThreshold: 75
        property int criticalThreshold: 90
        property string icon: "\uf4b8"
        property string errorIcon: "\uf4b9"
        property int iconSize: theme.bar.iconFont.pixelSize
        property bool tooltip: true
        property string hotkey: ""
        property int popupWidth: 380
        property string popupAlignment: "center"

        property color textColor: theme.colors.text
        property color accentColor: theme.colors.accent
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
        theme: copilotWidget.theme
    }

    property bool showAlternate: false

    readonly property string edge: bar.edge
    readonly property bool hasError: monitor.error !== ""
    readonly property color stateColor: {
        if (hasError)
            return settings.criticalColor
        if (monitor.percentUsed >= settings.criticalThreshold)
            return settings.criticalColor
        if (monitor.percentUsed >= settings.warningThreshold)
            return settings.warningColor
        return settings.textColor
    }
    readonly property string activeIcon: hasError ? settings.errorIcon : settings.icon
    readonly property real maxDailyCredits: {
        if (!popup.visible)
            return 1
        let peak = 1
        for (const item of monitor.dailyUsage)
            peak = Math.max(peak, Number(item.credits ?? 0))
        return peak
    }

    function formatCredits(value: real): string {
        return Math.abs(value - Math.round(value)) < 0.05 ? String(Math.round(value)) : value.toFixed(1)
    }

    function formatLabel(template: string): string {
        return template.replace(/\{(icon|used|allowance|percent|cost)\}/g, (_, key) => {
            switch (key) {
            case "used":
                return formatCredits(monitor.totalCredits)
            case "allowance":
                return String(monitor.allowance)
            case "percent":
                return String(Math.round(monitor.percentUsed))
            case "cost":
                return "$" + monitor.totalCost.toFixed(2)
            default:
                return ""
            }
        }).trim()
    }

    function placePopup() {
        popup.place(copilotWidget, edge, settings.popupGap, settings.popupAlignment)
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
    Accessible.name: qsTr("GitHub Copilot Usage")
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()
    Component.onDestruction: popup.hide()

    readonly property QtObject monitor: copilotWidget.bar.context.createService("CopilotUsageMonitor", copilotWidget)
    Binding { target: copilotWidget.monitor; property: "token"; value: copilotWidget.settings.token }
    Binding { target: copilotWidget.monitor; property: "plan"; value: copilotWidget.settings.plan }
    Binding { target: copilotWidget.monitor; property: "updateInterval"; value: copilotWidget.settings.updateInterval }
    Binding { target: copilotWidget.monitor; property: "includeChart"; value: copilotWidget.settings.includeChart }
    Binding { target: copilotWidget.monitor; property: "active"; value: copilotWidget.visible && (copilotWidget.Window.window?.visible ?? true) }

    Hotkey {
        keys: copilotWidget.settings.hotkey
        onActivated: copilotWidget.togglePopup()
    }

    Connections {
        target: copilotWidget.Window.window

        function onVisibleChanged() {
            if (!copilotWidget.Window.window?.visible)
                popup.hide()
        }

        function onXChanged() {
            if (popup.visible)
                copilotWidget.placePopup()
        }

        function onYChanged() {
            if (popup.visible)
                copilotWidget.placePopup()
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
            visible: copilotWidget.activeIcon !== ""
            text: copilotWidget.activeIcon
            textFormat: Text.PlainText
            color: copilotWidget.stateColor
            font.family: copilotWidget.settings.iconFont.family
            font.weight: copilotWidget.settings.iconFont.weight
            font.variableAxes: copilotWidget.settings.iconFont.variableAxes
            font.pixelSize: copilotWidget.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && (!copilotWidget.bar.vertical || copilotWidget.activeIcon === "")
            text: copilotWidget.formatLabel(copilotWidget.showAlternate ? copilotWidget.settings.alternateLabel : copilotWidget.settings.label)
            textFormat: Text.PlainText
            color: copilotWidget.stateColor
            font: copilotWidget.settings.font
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
                copilotWidget.togglePopup()
            else
                copilotWidget.showAlternate = !copilotWidget.showAlternate
        }
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: copilotWidget.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: copilotWidget.hasError ? monitor.error
            : qsTr("%1 / %2 credits (%3%)")
                .arg(copilotWidget.formatCredits(monitor.totalCredits))
                .arg(monitor.allowance)
                .arg(Math.round(monitor.percentUsed))
        x: copilotWidget.edge === "left" ? copilotWidget.width + 6
            : copilotWidget.edge === "right" ? -implicitWidth - 6
            : (copilotWidget.width - implicitWidth) / 2
        y: copilotWidget.bar.vertical ? (copilotWidget.height - implicitHeight) / 2
            : copilotWidget.edge === "bottom" ? -implicitHeight - 6 : copilotWidget.height + 6
    }

    BackdropPopup {
        id: popup

        anchor: copilotWidget
        theme: copilotWidget.theme
        font: copilotWidget.settings.popupFont
        backdropItem: card
        width: copilotWidget.settings.popupWidth
        height: bodyCol.implicitHeight + 32

        Rectangle {
            id: card

            anchors.fill: parent
            radius: copilotWidget.settings.popupRadius
            color: copilotWidget.settings.popupColor
            border.color: copilotWidget.settings.popupBorderColor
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

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Text {
                            text: qsTr("GitHub Copilot")
                            textFormat: Text.PlainText
                            color: copilotWidget.settings.popupTextColor
                            font: copilotWidget.settings.popupTitleFont
                        }

                        Text {
                            visible: monitor.username !== ""
                            text: "@" + monitor.username + " · " + monitor.plan
                            textFormat: Text.PlainText
                            color: copilotWidget.settings.popupSecondaryTextColor
                            font: copilotWidget.settings.popupSmallFont
                        }
                    }

                    Button {
                        flat: true
                        text: copilotWidget.settings.refreshIcon
                        font.family: copilotWidget.settings.popupIconFont.family
                        font.pixelSize: copilotWidget.settings.popupIconSize
                        onClicked: monitor.refresh()
                    }
                }

                Text {
                    visible: copilotWidget.hasError
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: monitor.error
                    textFormat: Text.PlainText
                    color: copilotWidget.settings.criticalColor
                    font: copilotWidget.settings.popupFont
                }

                Rectangle {
                    visible: !copilotWidget.hasError
                    Layout.fillWidth: true
                    implicitHeight: quotaCol.implicitHeight + 20
                    radius: 8
                    color: copilotWidget.settings.popupCardColor
                    border.color: copilotWidget.settings.popupCardBorderColor
                    border.width: 1

                    ColumnLayout {
                        id: quotaCol

                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true

                            Text {
                                Layout.fillWidth: true
                                text: qsTr("%1 / %2 credits")
                                    .arg(copilotWidget.formatCredits(monitor.totalCredits))
                                    .arg(monitor.allowance)
                                textFormat: Text.PlainText
                                color: copilotWidget.settings.popupTextColor
                                font: copilotWidget.settings.popupFont
                            }

                            Text {
                                text: "$" + monitor.totalCost.toFixed(2)
                                textFormat: Text.PlainText
                                color: copilotWidget.settings.popupSecondaryTextColor
                                font: copilotWidget.settings.popupSmallFont
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 6
                            radius: 3
                            color: copilotWidget.settings.popupSecondaryBackgroundColor

                            Rectangle {
                                height: parent.height
                                width: Math.min(parent.width, Math.round(parent.width * Math.min(100, monitor.percentUsed) / 100))
                                radius: 3
                                color: monitor.percentUsed >= copilotWidget.settings.criticalThreshold ? copilotWidget.settings.criticalColor
                                    : monitor.percentUsed >= copilotWidget.settings.warningThreshold ? copilotWidget.settings.warningColor
                                    : copilotWidget.settings.accentColor
                            }
                        }
                    }
                }

                Row {
                    visible: copilotWidget.settings.includeChart && monitor.dailyUsage.length > 0
                    Layout.fillWidth: true
                    Layout.preferredHeight: 44
                    height: 44
                    spacing: 2

                    Repeater {
                        model: popup.visible ? monitor.dailyUsage : []

                        delegate: Item {
                            id: dayBar

                            required property var modelData

                            width: Math.max(2, (bodyCol.width - Math.max(0, monitor.dailyUsage.length - 1) * 2) / Math.max(1, monitor.dailyUsage.length))
                            height: 44

                            Rectangle {
                                anchors.bottom: parent.bottom
                                width: parent.width
                                height: Math.max(2, Math.round(44 * Number(dayBar.modelData.credits ?? 0) / copilotWidget.maxDailyCredits))
                                radius: 1
                                color: copilotWidget.settings.accentColor
                            }
                        }
                    }
                }

                ColumnLayout {
                    visible: monitor.creditsByModel.length > 0
                    Layout.fillWidth: true
                    spacing: 6

                    Repeater {
                        model: monitor.creditsByModel.slice(0, 5)

                        delegate: RowLayout {
                            required property var modelData

                            Layout.fillWidth: true

                            Text {
                                Layout.fillWidth: true
                                text: String(modelData.model ?? "")
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: copilotWidget.settings.popupTextColor
                                font: copilotWidget.settings.popupSmallFont
                            }

                            Text {
                                text: copilotWidget.formatCredits(Number(modelData.credits ?? 0))
                                textFormat: Text.PlainText
                                color: copilotWidget.settings.popupSecondaryTextColor
                                font: copilotWidget.settings.popupSmallFont
                            }
                        }
                    }
                }
            }
        }
    }
}
