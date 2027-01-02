pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: marketTicker

    component Settings: QtObject {
        required property Theme theme

        property string icon: "\ue9d9"
        property int iconSize: theme.bar.iconFont.pixelSize
        property list<string> symbols: ["BTC-USD", "ETH-USD"]
        property string currency: "USD"
        property int refreshSeconds: 60
        property bool showPercentChange: true
        property bool cycleInLabel: true
        property int cycleSeconds: 8
        property bool tooltip: true
        property int popupWidth: 320
        property string popupAlignment: "center"
        property color textColor: theme.colors.text
        property color upColor: theme.colors.success
        property color downColor: theme.colors.critical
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
        property string refreshIcon: "\ue72c"
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: marketTicker.theme
    }
    readonly property QtObject service: (marketTicker.bar.context
        ? marketTicker.bar.context.createService("MarketTickerService", marketTicker)
        : Environment.createService("MarketTickerService", marketTicker))

    readonly property string edge: bar.edge
    property int currentIndex: 0
    readonly property var quoteList: service ? service.quotes : []
    readonly property int quoteCount: quoteList.length
    readonly property var activeQuote: quoteCount > 0 ? quoteList[currentIndex % quoteCount] : null

    function formatPrice(value: real): string {
        const num = Number(value)
        if (!isFinite(num))
            return "—"
        if (Math.abs(num) >= 1000)
            return num.toFixed(0)
        if (Math.abs(num) >= 1)
            return num.toFixed(2)
        return num.toFixed(4)
    }

    function formatChange(pct: real): string {
        const num = Number(pct)
        if (!isFinite(num))
            return ""
        const sign = num >= 0 ? "+" : ""
        return `${sign}${num.toFixed(2)}%`
    }

    function labelText(): string {
        if (!activeQuote)
            return settings.symbols.length > 0 ? settings.symbols[0] : "—"
        const base = `${activeQuote.symbol} ${formatPrice(activeQuote.price)}`
        if (!settings.showPercentChange)
            return base
        return `${base} ${formatChange(activeQuote.changePercent)}`
    }

    function placePopup() {
        popup.place(marketTicker, edge, settings.popupGap, settings.popupAlignment)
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
    Accessible.name: qsTr("Market ticker: %1").arg(labelText())
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()

    Component.onDestruction: popup.hide()

    Binding {
        target: marketTicker.service
        property: "symbols"
        value: marketTicker.settings.symbols
        when: marketTicker.service !== null
    }

    Binding {
        target: marketTicker.service
        property: "currency"
        value: marketTicker.settings.currency
        when: marketTicker.service !== null
    }

    Binding {
        target: marketTicker.service
        property: "refreshSeconds"
        value: marketTicker.settings.refreshSeconds
        when: marketTicker.service !== null
    }

    Binding {
        target: marketTicker.service
        property: "active"
        value: marketTicker.visible
        when: marketTicker.service !== null
    }

    Timer {
        interval: Math.max(2, marketTicker.settings.cycleSeconds) * 1000
        repeat: true
        running: marketTicker.visible && marketTicker.settings.cycleInLabel && marketTicker.quoteCount > 1
        onTriggered: {
            if (marketTicker.quoteCount > 0)
                marketTicker.currentIndex = (marketTicker.currentIndex + 1) % marketTicker.quoteCount
        }
    }

    Connections {
        target: marketTicker.Window.window
        function onVisibleChanged() {
            if (!marketTicker.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) marketTicker.placePopup() }
        function onYChanged() { if (popup.visible) marketTicker.placePopup() }
    }

    Connections {
        target: popup
        function onHeightChanged() { if (popup.visible) marketTicker.placePopup() }
    }

    Row {
        id: barRow

        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: marketTicker.settings.icon
            textFormat: Text.PlainText
            color: marketTicker.activeQuote
                ? (marketTicker.activeQuote.changePercent >= 0 ? marketTicker.settings.upColor : marketTicker.settings.downColor)
                : marketTicker.settings.textColor
            font.family: marketTicker.settings.iconFont.family
            font.weight: marketTicker.settings.iconFont.weight
            font.variableAxes: marketTicker.settings.iconFont.variableAxes
            font.pixelSize: marketTicker.settings.iconSize
        }

        Label {
            id: label

            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: !marketTicker.bar.vertical
            text: marketTicker.labelText()
            textFormat: Text.PlainText
            color: marketTicker.settings.textColor
            font: marketTicker.settings.font
        }
    }

    MouseArea {
        id: mouseArea

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: marketTicker.togglePopup()
    }

    ToolTip {
        popupType: Popup.Window
        visible: marketTicker.settings.tooltip && mouseArea.containsMouse && !popup.visible
        delay: 400
        text: qsTr("Market Watchlist (%1)").arg(marketTicker.settings.currency)
        x: marketTicker.edge === "left" ? marketTicker.width + marketTicker.settings.popupGap
            : marketTicker.edge === "right" ? -implicitWidth - marketTicker.settings.popupGap
            : (marketTicker.width - implicitWidth) / 2
        y: marketTicker.bar.vertical ? (marketTicker.height - implicitHeight) / 2
            : marketTicker.edge === "bottom" ? -implicitHeight - marketTicker.settings.popupGap
            : marketTicker.height + marketTicker.settings.popupGap
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        title: qsTr("Market Ticker")
        width: marketTicker.settings.popupWidth
        height: popupContent.implicitHeight
        anchor: marketTicker
        font: marketTicker.settings.popupFont
        theme: marketTicker.theme
        backdropItem: surface
        enter: NumberAnimation {
            target: popup
            property: "reveal"
            to: 1
            duration: marketTicker.settings.popupOpenDuration
            easing.type: Easing.OutCubic
        }
        exit: NumberAnimation {
            target: popup
            property: "reveal"
            to: 0
            duration: marketTicker.settings.popupCloseDuration
            easing.type: Easing.InCubic
        }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }

        Rectangle {
            id: surface

            anchors.fill: parent
            radius: marketTicker.settings.popupRadius
            color: marketTicker.settings.popupColor
            border.width: 1
            border.color: marketTicker.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.9 + popup.reveal * 0.1
            transformOrigin: marketTicker.edge === "bottom" ? Item.Bottom
                : marketTicker.edge === "left" ? Item.Left
                : marketTicker.edge === "right" ? Item.Right : Item.Top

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
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Watchlist (%1)").arg(marketTicker.settings.currency)
                        textFormat: Text.PlainText
                        color: marketTicker.settings.popupTextColor
                        font: marketTicker.settings.popupTitleFont
                    }

                    Item {
                        implicitWidth: 28
                        implicitHeight: 28
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Refresh")
                        Accessible.onPressAction: { if (marketTicker.service) marketTicker.service.refresh() }

                        Rectangle {
                            anchors.fill: parent
                            radius: 4
                            color: refreshArea.containsMouse ? marketTicker.settings.popupHoverColor : "transparent"
                        }

                        Text {
                            anchors.centerIn: parent
                            text: marketTicker.settings.refreshIcon
                            textFormat: Text.PlainText
                            color: marketTicker.settings.popupTextColor
                            font.family: marketTicker.settings.popupIconFont.family
                            font.weight: marketTicker.settings.popupIconFont.weight
                            font.variableAxes: marketTicker.settings.popupIconFont.variableAxes
                            font.pixelSize: 13
                        }

                        MouseArea {
                            id: refreshArea

                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: { if (marketTicker.service) marketTicker.service.refresh() }
                        }
                    }
                }

                LoadingLine {
                    Layout.fillWidth: true
                    running: marketTicker.service ? marketTicker.service.loading : false
                    trackColor: marketTicker.settings.popupDividerColor
                }

                Text {
                    visible: marketTicker.quoteCount === 0
                    Layout.fillWidth: true
                    Layout.margins: 16
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("No quotes available yet.")
                    textFormat: Text.PlainText
                    color: marketTicker.settings.popupSecondaryTextColor
                    font: marketTicker.settings.popupFont
                }

                ListView {
                    visible: marketTicker.quoteCount > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: 12
                    Layout.rightMargin: 12
                    Layout.topMargin: 8
                    Layout.bottomMargin: 12
                    implicitHeight: Math.min(contentHeight, 280)
                    clip: true
                    reuseItems: true
                    spacing: 6
                    model: marketTicker.quoteList

                    delegate: Rectangle {
                        required property var modelData
                        required property int index

                        width: ListView.view.width
                        implicitHeight: 42
                        radius: 6
                        color: rowArea.containsMouse
                            ? marketTicker.settings.popupHoverColor
                            : marketTicker.settings.popupCardColor
                        border.width: 1
                        border.color: marketTicker.settings.popupCardBorderColor

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 8

                            Text {
                                Layout.fillWidth: true
                                text: modelData.symbol || ""
                                textFormat: Text.PlainText
                                color: marketTicker.settings.popupTextColor
                                font: marketTicker.settings.popupFont
                            }

                            Text {
                                text: marketTicker.formatPrice(modelData.price)
                                textFormat: Text.PlainText
                                color: marketTicker.settings.popupTextColor
                                font: marketTicker.settings.popupFont
                            }

                            Text {
                                visible: marketTicker.settings.showPercentChange
                                text: marketTicker.formatChange(modelData.changePercent)
                                textFormat: Text.PlainText
                                color: modelData.changePercent >= 0
                                    ? marketTicker.settings.upColor
                                    : marketTicker.settings.downColor
                                font: marketTicker.settings.popupSmallFont
                            }
                        }

                        MouseArea {
                            id: rowArea

                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: marketTicker.currentIndex = index
                        }
                    }
                }
            }
        }
    }
}
