pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: colorPicker

    component Settings: QtObject {
        required property Theme theme

        property string icon: "\uef3c"
        property string outputFormat: "hex"
        property bool uppercaseHex: true
        property int maxSwatches: 12
        property bool autoCopy: true
        property int swatchSize: 22
        property string hotkey: ""
        property bool tooltip: true

        property color textColor: theme.colors.text
        property font font
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
        property int iconSize: theme.bar.iconFont.pixelSize

        property int popupWidth: 272
        property string popupAlignment: "center"
        property color popupColor: theme.popup.background
        property color popupBorderColor: theme.popup.border
        property color popupTextColor: theme.colors.text
        property color popupSecondaryTextColor: theme.colors.textSecondary
        property color popupTertiaryTextColor: theme.colors.textTertiary
        property color popupDividerColor: theme.colors.divider
        property color popupHoverColor: theme.colors.hover
        property color popupControlColor: theme.colors.control
        property color popupControlHoverColor: theme.colors.controlHover
        property color popupControlBorderColor: theme.colors.controlBorder
        property color popupAccentColor: theme.colors.accent
        property color popupTextOnAccentColor: theme.colors.textOnAccent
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
        popupTitleFont.pixelSize: 15
        popupTitleFont.weight: 600
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: colorPicker.theme
    }

    readonly property string edge: bar.edge
    readonly property QtObject service: colorPicker.bar.context
        ? colorPicker.bar.context.createService("ColorPickerService", colorPicker)
        : Environment.createService("ColorPickerService", colorPicker)

    property string currentFormat: settings.outputFormat
    property var swatches: []
    property bool loadedSwatches: false

    readonly property string currentDisplayValue: {
        const fmt = currentFormat.toLowerCase()
        if (fmt === "rgb")
            return service.lastRgb
        if (fmt === "hsl")
            return service.lastHsl
        return service.lastHex
    }

    readonly property string swatchFile: dataFolder.file("swatches.json")

    function parseHexToRgb(hexText: string) {
        const cleaned = (hexText || "").replace("#", "")
        if (cleaned.length !== 6)
            return null
        const r = parseInt(cleaned.slice(0, 2), 16)
        const g = parseInt(cleaned.slice(2, 4), 16)
        const b = parseInt(cleaned.slice(4, 6), 16)
        if (isNaN(r) || isNaN(g) || isNaN(b))
            return null
        return { r: r, g: g, b: b }
    }

    function loadSwatches() {
        if (loadedSwatches)
            return
        loadedSwatches = true
        if (!swatchFile)
            return
        try {
            const raw = FileStore.read(swatchFile)
            if (raw) {
                const parsed = JSON.parse(raw)
                if (Array.isArray(parsed))
                    swatches = parsed.slice(0, Math.max(1, settings.maxSwatches))
            }
        } catch (err) {
            swatches = []
        }
    }

    function saveSwatches() {
        if (!swatchFile)
            return
        FileStore.write(swatchFile, JSON.stringify(swatches, null, 2))
    }

    function recordSwatch(hexValue: string) {
        const rgb = parseHexToRgb(hexValue)
        if (!rgb)
            return
        const normalized = hexValue.toUpperCase()
        const next = [{ hex: normalized, r: rgb.r, g: rgb.g, b: rgb.b }]
        for (let i = 0; i < swatches.length; i++) {
            const item = swatches[i]
            if (item && String(item.hex || "").toUpperCase() !== normalized)
                next.push(item)
        }
        swatches = next.slice(0, Math.max(1, settings.maxSwatches))
        saveSwatches()
    }

    function pickColor() {
        service.pickAtCursor(currentFormat)
        recordSwatch(service.lastHex)
    }

    function selectSwatch(item: var) {
        if (!item)
            return
        service.setColorRgb(Number(item.r), Number(item.g), Number(item.b), currentFormat)
    }

    function clearSwatches() {
        swatches = []
        saveSwatches()
    }

    function placePopup() {
        popup.place(colorPicker, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
        } else {
            loadSwatches()
            placePopup()
            popup.open()
        }
    }

    implicitWidth: barRow.implicitWidth
    implicitHeight: barRow.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Color Picker: %1").arg(currentDisplayValue)
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: pickColor()
    Keys.onSpacePressed: togglePopup()

    Component.onCompleted: loadSwatches()
    Component.onDestruction: popup.hide()

    DataFolder {
        id: dataFolder
    }

    Binding { target: colorPicker.service; property: "objectName"; value: "service" }
    Binding { target: colorPicker.service; property: "uppercaseHex"; value: colorPicker.settings.uppercaseHex }
    Binding { target: colorPicker.service; property: "autoCopy"; value: colorPicker.settings.autoCopy }

    Hotkey {
        keys: colorPicker.settings.hotkey
        onActivated: colorPicker.pickColor()
    }

    Connections {
        target: colorPicker.Window.window
        function onVisibleChanged() {
            if (!colorPicker.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) colorPicker.placePopup() }
        function onYChanged() { if (popup.visible) colorPicker.placePopup() }
    }

    Connections {
        target: popup
        function onHeightChanged() { if (popup.visible) colorPicker.placePopup() }
    }

    Row {
        id: barRow

        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: colorPicker.settings.icon
            textFormat: Text.PlainText
            color: colorPicker.settings.textColor
            font.family: colorPicker.settings.iconFont.family
            font.weight: colorPicker.settings.iconFont.weight
            font.variableAxes: colorPicker.settings.iconFont.variableAxes
            font.pixelSize: colorPicker.settings.iconSize
        }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 10
            height: 10
            radius: 3
            color: colorPicker.service.lastHex
            border.width: 1
            border.color: colorPicker.settings.popupDividerColor
        }

        Label {
            anchors.verticalCenter: parent.verticalCenter
            visible: !colorPicker.bar.vertical
            text: colorPicker.currentDisplayValue
            textFormat: Text.PlainText
            color: colorPicker.settings.textColor
            font: colorPicker.settings.font
        }
    }

    MouseArea {
        id: area

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            if (mouse.button === Qt.RightButton)
                colorPicker.pickColor()
            else
                colorPicker.togglePopup()
        }
    }

    ToolTip {
        popupType: Popup.Window
        visible: colorPicker.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: qsTr("Color Picker · %1\nRight-click to sample cursor").arg(colorPicker.currentDisplayValue)
        x: colorPicker.edge === "left" ? colorPicker.width + colorPicker.settings.popupGap
            : colorPicker.edge === "right" ? -implicitWidth - colorPicker.settings.popupGap : (colorPicker.width - implicitWidth) / 2
        y: colorPicker.bar.vertical ? (colorPicker.height - implicitHeight) / 2
            : colorPicker.edge === "bottom" ? -implicitHeight - colorPicker.settings.popupGap : colorPicker.height + colorPicker.settings.popupGap
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        title: "Color Picker"
        width: colorPicker.settings.popupWidth
        height: popupContent.implicitHeight
        anchor: colorPicker
        font: colorPicker.settings.popupFont
        theme: colorPicker.theme
        backdropItem: surface
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: colorPicker.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: colorPicker.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }

        Rectangle {
            id: surface

            anchors.fill: parent
            radius: colorPicker.settings.popupRadius
            color: colorPicker.settings.popupColor
            border.width: 1
            border.color: colorPicker.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.9 + popup.reveal * 0.1
            transformOrigin: colorPicker.edge === "bottom" ? Item.Bottom
                : colorPicker.edge === "left" ? Item.Left
                : colorPicker.edge === "right" ? Item.Right : Item.Top

            ColumnLayout {
                id: popupContent

                width: parent.width
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 14
                    Layout.topMargin: 12
                    Layout.bottomMargin: 10

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Color Picker")
                        textFormat: Text.PlainText
                        color: colorPicker.settings.popupTextColor
                        font: colorPicker.settings.popupTitleFont
                    }

                    Button {
                        text: qsTr("Pick")
                        leftPadding: 10
                        rightPadding: 10
                        topPadding: 5
                        bottomPadding: 5
                        font: colorPicker.settings.popupFont
                        onClicked: colorPicker.pickColor()
                        background: Rectangle {
                            radius: 5
                            color: colorPicker.settings.popupAccentColor
                        }
                        contentItem: Text {
                            text: parent.text
                            textFormat: Text.PlainText
                            font: parent.font
                            color: colorPicker.settings.popupTextOnAccentColor
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: colorPicker.settings.popupDividerColor
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 14
                    spacing: 12

                    Rectangle {
                        Layout.preferredWidth: 44
                        Layout.preferredHeight: 44
                        radius: 8
                        color: colorPicker.service.lastHex
                        border.width: 1
                        border.color: colorPicker.settings.popupBorderColor
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Text {
                            Layout.fillWidth: true
                            text: colorPicker.currentDisplayValue
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: colorPicker.settings.popupTextColor
                            font: colorPicker.settings.popupTitleFont
                        }

                        Row {
                            spacing: 6

                            Repeater {
                                model: ["hex", "rgb", "hsl"]

                                delegate: Button {
                                    required property string modelData

                                    text: modelData.toUpperCase()
                                    leftPadding: 8
                                    rightPadding: 8
                                    topPadding: 3
                                    bottomPadding: 3
                                    font: colorPicker.settings.popupSmallFont
                                    onClicked: {
                                        colorPicker.currentFormat = modelData
                                    }
                                    background: Rectangle {
                                        radius: 4
                                        color: colorPicker.currentFormat === parent.modelData
                                            ? colorPicker.settings.popupAccentColor
                                            : colorPicker.settings.popupControlColor
                                        border.width: 1
                                        border.color: colorPicker.currentFormat === parent.modelData
                                            ? colorPicker.settings.popupAccentColor
                                            : colorPicker.settings.popupControlBorderColor
                                    }
                                    contentItem: Text {
                                        text: parent.text
                                        textFormat: Text.PlainText
                                        font: parent.font
                                        color: colorPicker.currentFormat === parent.modelData
                                            ? colorPicker.settings.popupTextOnAccentColor
                                            : colorPicker.settings.popupTextColor
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: colorPicker.settings.popupDividerColor
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: 14
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            Layout.fillWidth: true
                            text: qsTr("Recent Swatches")
                            textFormat: Text.PlainText
                            color: colorPicker.settings.popupSecondaryTextColor
                            font: colorPicker.settings.popupSmallFont
                        }

                        Button {
                            visible: colorPicker.swatches.length > 0
                            text: qsTr("Clear")
                            leftPadding: 6
                            rightPadding: 6
                            topPadding: 2
                            bottomPadding: 2
                            font: colorPicker.settings.popupSmallFont
                            onClicked: colorPicker.clearSwatches()
                            background: Rectangle {
                                radius: 4
                                color: parent.hovered ? colorPicker.settings.popupHoverColor : "transparent"
                            }
                            contentItem: Text {
                                text: parent.text
                                textFormat: Text.PlainText
                                font: parent.font
                                color: colorPicker.settings.popupSecondaryTextColor
                            }
                        }
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 6
                        visible: colorPicker.swatches.length > 0

                        Repeater {
                            model: colorPicker.swatches

                            delegate: Rectangle {
                                required property var modelData

                                width: colorPicker.settings.swatchSize
                                height: colorPicker.settings.swatchSize
                                radius: 5
                                color: String(modelData?.hex || "transparent")
                                border.width: 1
                                border.color: swatchArea.containsMouse
                                    ? colorPicker.settings.popupAccentColor
                                    : colorPicker.settings.popupBorderColor

                                MouseArea {
                                    id: swatchArea

                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: colorPicker.selectSwatch(parent.modelData)
                                }
                            }
                        }
                    }

                    Text {
                        visible: colorPicker.swatches.length === 0
                        text: qsTr("No recent colors yet.")
                        textFormat: Text.PlainText
                        color: colorPicker.settings.popupTertiaryTextColor
                        font: colorPicker.settings.popupSmallFont
                    }
                }
            }
        }
    }
}
