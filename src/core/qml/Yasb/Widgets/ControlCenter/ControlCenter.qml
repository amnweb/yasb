pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: controlCenter

    component Settings: QtObject {
        required property Theme theme

        property string icon: "\ue713"
        property int iconSize: theme.bar.iconFont.pixelSize
        property string label: ""
        property string dndMode: "priority"
        property bool showWifi: true
        property bool showBluetooth: true
        property bool showDnd: true
        property bool showVolume: true
        property bool showMicrophone: true
        property bool showBrightness: true
        property bool showScreenshot: true
        property bool showPowerMenu: true
        property list<string> powerMenuItems: ["sleep", "hibernate", "restart", "shutdown"]
        property bool tooltip: true
        property int popupWidth: 360
        property string popupAlignment: "center"
        property color accentColor: theme.colors.accent
        property color textColor: theme.colors.text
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
        property color popupCardColor: theme.colors.card
        property color popupCardBorderColor: theme.colors.cardBorder
        property color popupControlColor: theme.colors.control
        property color popupControlHoverColor: theme.colors.controlHover
        property color popupControlBorderColor: theme.colors.controlBorder
        property color popupDividerColor: theme.colors.divider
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
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: controlCenter.theme
    }

    readonly property bool dark: theme.dark
    readonly property string edge: bar.edge
    readonly property var powerActionMeta: ({
        lock: { label: qsTr("Lock"), icon: "\ue72e" },
        signout: { label: qsTr("Sign out"), icon: "\uf3b1" },
        sleep: { label: qsTr("Sleep"), icon: "\ue708" },
        hibernate: { label: qsTr("Hibernate"), icon: "\ue823" },
        restart: { label: qsTr("Restart"), icon: "\ue777" },
        shutdown: { label: qsTr("Shut down"), icon: "\ue7e8" },
        force_restart: { label: qsTr("Force restart"), icon: "\ue777" },
        force_shutdown: { label: qsTr("Force shut down"), icon: "\ue7e8" }
    })
    readonly property var configuredPowerItems: {
        const raw = settings.powerMenuItems
        if (!raw || raw.length === undefined)
            return []
        const result = []
        for (let i = 0; i < raw.length; i++) {
            const action = raw[i]
            if (typeof action === "string" && powerActionMeta[action] !== undefined)
                result.push(action)
        }
        return result
    }

    function powerActionLabel(action: string): string {
        return powerActionMeta[action]?.label ?? action
    }

    function powerActionIcon(action: string): string {
        return powerActionMeta[action]?.icon ?? ""
    }

    function runPowerAction(action: string) {
        if (powerActionMeta[action] === undefined)
            return
        power.run(action)
        popup.close()
    }

    function placePopup() {
        popup.place(controlCenter, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
        } else {
            popup.expandedSection = ""
            if (settings.showBrightness)
                brightness.refresh()
            placePopup()
            popup.open()
        }
    }

    function toggleWifi() { wifi.setEnabled(!wifi.enabled) }
    function toggleBluetooth() { bluetooth.setRadio(!bluetooth.radioOn) }
    function toggleDnd() { dnd.toggle(settings.dndMode) }
    function setOutputVolume(value: int) { audioOutput.setVolume(value) }
    function setOutputMuted(muted: bool) { audioOutput.setMuted(muted) }
    function setInputVolume(value: int) { audioInput.setVolume(value) }
    function setInputMuted(muted: bool) { audioInput.setMuted(muted) }
    function setBrightness(value: int) { brightness.setBrightness(value) }

    implicitWidth: barRow.implicitWidth
    implicitHeight: barRow.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Control Center")
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()

    Component.onDestruction: popup.hide()

    AudioOutput { id: audioOutput }
    AudioInput { id: audioInput }
    DisplayBrightness {
        id: brightness
        window: controlCenter.Window.window
    }
    WifiNetworks {
        id: wifi
        watching: popup.visible && controlCenter.settings.showWifi
    }
    BluetoothMonitor {
        id: bluetooth
        watching: popup.visible && controlCenter.settings.showBluetooth
    }
    DoNotDisturb { id: dnd }
    PowerSession { id: power }

    Connections {
        target: controlCenter.Window.window
        function onVisibleChanged() {
            if (!controlCenter.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) controlCenter.placePopup() }
        function onYChanged() { if (popup.visible) controlCenter.placePopup() }
    }

    Connections {
        target: popup
        function onHeightChanged() { if (popup.visible) controlCenter.placePopup() }
    }

    Row {
        id: barRow
        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            text: controlCenter.settings.icon
            textFormat: Text.PlainText
            color: controlCenter.settings.textColor
            font.family: controlCenter.settings.iconFont.family
            font.weight: controlCenter.settings.iconFont.weight
            font.variableAxes: controlCenter.settings.iconFont.variableAxes
            font.pixelSize: controlCenter.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && !controlCenter.bar.vertical
            text: controlCenter.settings.label
            textFormat: Text.PlainText
            color: controlCenter.settings.textColor
            font: controlCenter.settings.font
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: controlCenter.togglePopup()
    }

    ToolTip {
        popupType: Popup.Window
        visible: controlCenter.settings.tooltip && mouse.containsMouse && !popup.visible
        delay: 400
        text: qsTr("Control Center")
        x: controlCenter.edge === "left" ? controlCenter.width + 6 : controlCenter.edge === "right" ? -implicitWidth - 6 : (controlCenter.width - implicitWidth) / 2
        y: controlCenter.bar.vertical ? (controlCenter.height - implicitHeight) / 2 : controlCenter.edge === "bottom" ? -implicitHeight - 6 : controlCenter.height + 6
    }

    component QuickTile: Rectangle {
        id: tile

        property string glyph: ""
        property string title: ""
        property string subtitle: ""
        property bool active: false
        property bool canExpand: false
        property bool expanded: false
        signal toggled()
        signal expandClicked()

        Layout.fillWidth: true
        implicitHeight: 58
        radius: 8
        color: active ? controlCenter.settings.accentColor : controlCenter.settings.popupControlColor
        border.width: 1
        border.color: active ? "transparent" : controlCenter.settings.popupControlBorderColor

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: tile.toggled()
        }

        RowLayout {
            anchors.fill: parent
            anchors.margins: 10
            spacing: 8

            Text {
                text: tile.glyph
                color: tile.active ? controlCenter.theme.colors.textOnAccent : controlCenter.settings.popupTextColor
                font.family: controlCenter.settings.popupIconFont.family
                font.weight: controlCenter.settings.popupIconFont.weight
                font.variableAxes: controlCenter.settings.popupIconFont.variableAxes
                font.pixelSize: 16
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1

                Label {
                    Layout.fillWidth: true
                    text: tile.title
                    elide: Text.ElideRight
                    font: controlCenter.settings.popupFont
                    color: tile.active ? controlCenter.theme.colors.textOnAccent : controlCenter.settings.popupTextColor
                }

                Label {
                    Layout.fillWidth: true
                    visible: tile.subtitle !== ""
                    text: tile.subtitle
                    elide: Text.ElideRight
                    font: controlCenter.settings.popupSmallFont
                    color: tile.active ? controlCenter.theme.colors.textOnAccent : controlCenter.settings.popupSecondaryTextColor
                    opacity: tile.active ? 0.85 : 1.0
                }
            }

            AbstractButton {
                visible: tile.canExpand
                implicitWidth: 22
                implicitHeight: 22
                hoverEnabled: true
                onClicked: tile.expandClicked()
                contentItem: Text {
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    text: tile.expanded ? "\ue70e" : "\ue76c"
                    color: tile.active ? controlCenter.theme.colors.textOnAccent : controlCenter.settings.popupTextColor
                    font.family: controlCenter.settings.popupIconFont.family
                    font.pixelSize: 11
                }
            }
        }
    }

    component SliderRow: RowLayout {
        id: sliderRow

        property string glyph: ""
        property int value: 0
        property bool muted: false
        property bool canMute: true
        signal sliderMoved(int nextValue)
        signal muteClicked()

        Layout.fillWidth: true
        spacing: 10

        AbstractButton {
            implicitWidth: 28
            implicitHeight: 28
            enabled: sliderRow.canMute
            hoverEnabled: true
            onClicked: sliderRow.muteClicked()
            contentItem: Text {
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                text: sliderRow.glyph
                color: sliderRow.muted ? controlCenter.settings.popupTertiaryTextColor : controlCenter.settings.popupTextColor
                font.family: controlCenter.settings.popupIconFont.family
                font.pixelSize: 15
            }
        }

        Slider {
            id: controlSlider
            Layout.fillWidth: true
            from: 0
            to: 100
            stepSize: 1
            value: sliderRow.value
            onMoved: sliderRow.sliderMoved(Math.round(value))
        }

        Label {
            Layout.preferredWidth: 36
            horizontalAlignment: Text.AlignRight
            text: sliderRow.muted ? qsTr("Mute") : `${sliderRow.value}%`
            font: controlCenter.settings.popupSmallFont
            color: controlCenter.settings.popupSecondaryTextColor
        }
    }

    BackdropPopup {
        id: popup

        property real reveal: 0
        property string expandedSection: ""

        objectName: "menu"
        title: qsTr("Control Center")
        anchor: controlCenter
        font: controlCenter.settings.popupFont
        theme: controlCenter.theme
        backdropItem: panel
        width: controlCenter.settings.popupWidth
        height: Math.min(contentCol.implicitHeight, controlCenter.Screen.desktopAvailableHeight - 40)
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: controlCenter.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: controlCenter.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible) {
                reveal = 0
                if (powerMenu.opened)
                    powerMenu.close()
            }
        }

        Rectangle {
            id: panel
            anchors.fill: parent
            radius: controlCenter.settings.popupRadius
            color: controlCenter.settings.popupColor
            border.width: 1
            border.color: controlCenter.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            clip: true

            ColumnLayout {
                id: contentCol
                width: parent.width
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 16
                    spacing: 8

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Control Center")
                        font: controlCenter.settings.popupTitleFont
                        color: controlCenter.settings.popupTextColor
                    }

                    Button {
                        text: qsTr("Settings")
                        onClicked: {
                            Qt.openUrlExternally("ms-settings:")
                            popup.close()
                        }
                    }

                    ToolButton {
                        id: screenshotButton
                        objectName: "screenshotButton"
                        visible: controlCenter.settings.showScreenshot
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Screenshot")
                        ToolTip.visible: hovered
                        ToolTip.delay: 400
                        ToolTip.text: qsTr("Screenshot")
                        onClicked: {
                            popup.close()
                            Qt.openUrlExternally("ms-screenclip:")
                        }
                        contentItem: Text {
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            text: "\ue722"
                            color: controlCenter.settings.popupTextColor
                            font.family: controlCenter.settings.popupIconFont.family
                            font.pixelSize: 15
                        }
                    }

                    ToolButton {
                        id: powerMenuButton
                        objectName: "powerMenuButton"
                        visible: controlCenter.settings.showPowerMenu && controlCenter.configuredPowerItems.length > 0
                        Accessible.name: qsTr("Power options")
                        leftPadding: 8
                        rightPadding: 8
                        topPadding: 6
                        bottomPadding: 6
                        onClicked: {
                            if (powerMenu.opened)
                                powerMenu.close()
                            else
                                powerMenu.open()
                        }
                        contentItem: Text {
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            text: "\ue7e8"
                            color: controlCenter.settings.popupTextColor
                            font.family: controlCenter.settings.popupIconFont.family
                            font.weight: controlCenter.settings.popupIconFont.weight
                            font.variableAxes: controlCenter.settings.popupIconFont.variableAxes
                            font.pixelSize: 15
                        }

                        Menu {
                            id: powerMenu
                            objectName: "powerMenu"
                            x: powerMenuButton.width - implicitWidth
                            y: powerMenuButton.height + 4
                            popupType: Popup.Window
                            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
                            onAboutToShow: contentItem.Window.window?.raise()
                            font: controlCenter.settings.popupFont
                            palette.active.text: controlCenter.settings.popupTextColor
                            palette.inactive.text: controlCenter.settings.popupTextColor

                            background: Rectangle {
                                implicitWidth: 180
                                radius: controlCenter.theme.menu.radius
                                color: controlCenter.theme.menu.background
                                border.width: 1
                                border.color: controlCenter.theme.menu.border
                            }

                            Instantiator {
                                model: controlCenter.configuredPowerItems
                                delegate: MenuItem {
                                    id: powerMenuItem
                                    required property string modelData
                                    objectName: `powerMenuItem-${powerMenuItem.modelData}`
                                    text: controlCenter.powerActionLabel(powerMenuItem.modelData)
                                    onTriggered: controlCenter.runPowerAction(powerMenuItem.modelData)
                                    contentItem: RowLayout {
                                        spacing: 8
                                        Text {
                                            text: controlCenter.powerActionIcon(powerMenuItem.modelData)
                                            color: controlCenter.settings.popupTextColor
                                            font.family: controlCenter.settings.popupIconFont.family
                                            font.weight: controlCenter.settings.popupIconFont.weight
                                            font.variableAxes: controlCenter.settings.popupIconFont.variableAxes
                                            font.pixelSize: 14
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            text: controlCenter.powerActionLabel(powerMenuItem.modelData)
                                            font: controlCenter.settings.popupFont
                                            color: controlCenter.settings.popupTextColor
                                        }
                                    }
                                }
                                onObjectAdded: (index, object) => powerMenu.insertItem(index, object)
                                onObjectRemoved: (index, object) => powerMenu.removeItem(object)
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: controlCenter.settings.popupDividerColor
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: 14
                    spacing: 12

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 8
                        rowSpacing: 8

                        QuickTile {
                            objectName: "wifiTile"
                            visible: controlCenter.settings.showWifi
                            glyph: "\ue701"
                            title: qsTr("Wi-Fi")
                            subtitle: wifi.enabled ? qsTr("On") : qsTr("Off")
                            active: wifi.enabled
                            canExpand: wifi.available
                            expanded: popup.expandedSection === "wifi"
                            onToggled: controlCenter.toggleWifi()
                            onExpandClicked: popup.expandedSection = popup.expandedSection === "wifi" ? "" : "wifi"
                        }

                        QuickTile {
                            objectName: "bluetoothTile"
                            visible: controlCenter.settings.showBluetooth
                            glyph: "\ue702"
                            title: qsTr("Bluetooth")
                            subtitle: !bluetooth.radioOn ? qsTr("Off")
                                : bluetooth.connected.length > 0 ? bluetooth.connected[0] : qsTr("On")
                            active: bluetooth.radioOn
                            canExpand: true
                            expanded: popup.expandedSection === "bluetooth"
                            onToggled: controlCenter.toggleBluetooth()
                            onExpandClicked: popup.expandedSection = popup.expandedSection === "bluetooth" ? "" : "bluetooth"
                        }

                        QuickTile {
                            objectName: "dndTile"
                            visible: controlCenter.settings.showDnd
                            Layout.columnSpan: 2
                            glyph: dnd.status === "alarms" ? "\ue7ed" : "\uf4bd"
                            title: qsTr("Do Not Disturb")
                            subtitle: dnd.active ? dnd.status : dnd.available ? qsTr("Off") : qsTr("Unavailable")
                            active: dnd.active
                            enabled: dnd.available
                            onToggled: controlCenter.toggleDnd()
                        }
                    }

                    Rectangle {
                        visible: popup.expandedSection === "wifi"
                        Layout.fillWidth: true
                        implicitHeight: wifiListCol.implicitHeight + 16
                        radius: 8
                        color: controlCenter.settings.popupCardColor
                        border.width: 1
                        border.color: controlCenter.settings.popupCardBorderColor

                        ColumnLayout {
                            id: wifiListCol
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 4

                            Repeater {
                                model: popup.visible && popup.expandedSection === "wifi" ? wifi.networks : null

                                delegate: AbstractButton {
                                    required property string ssid
                                    required property bool connected
                                    required property bool known

                                    Layout.fillWidth: true
                                    implicitHeight: 30
                                    visible: ssid !== ""
                                    onClicked: connected ? wifi.disconnectNetwork() : (known ? wifi.connectTo(ssid, "", true) : Qt.openUrlExternally("ms-settings:network-wifi"))
                                    contentItem: RowLayout {
                                        Label {
                                            Layout.fillWidth: true
                                            text: ssid
                                            font: controlCenter.settings.popupFont
                                            color: controlCenter.settings.popupTextColor
                                        }
                                        Label {
                                            visible: connected
                                            text: qsTr("Connected")
                                            font: controlCenter.settings.popupSmallFont
                                            color: controlCenter.settings.accentColor
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Rectangle {
                        visible: popup.expandedSection === "bluetooth"
                        Layout.fillWidth: true
                        implicitHeight: btListCol.implicitHeight + 16
                        radius: 8
                        color: controlCenter.settings.popupCardColor
                        border.width: 1
                        border.color: controlCenter.settings.popupCardBorderColor

                        ColumnLayout {
                            id: btListCol
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 4

                            Repeater {
                                model: popup.visible && popup.expandedSection === "bluetooth" ? bluetooth.devices : null

                                delegate: AbstractButton {
                                    required property string address
                                    required property string name
                                    required property bool connected

                                    Layout.fillWidth: true
                                    implicitHeight: 30
                                    onClicked: connected ? bluetooth.disconnectDevice(address) : bluetooth.connectDevice(address)
                                    contentItem: RowLayout {
                                        Label {
                                            Layout.fillWidth: true
                                            text: name
                                            font: controlCenter.settings.popupFont
                                            color: controlCenter.settings.popupTextColor
                                        }
                                        Label {
                                            visible: connected
                                            text: qsTr("Connected")
                                            font: controlCenter.settings.popupSmallFont
                                            color: controlCenter.settings.accentColor
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: slidersCol.implicitHeight + 20
                        radius: 8
                        color: controlCenter.settings.popupCardColor
                        border.width: 1
                        border.color: controlCenter.settings.popupCardBorderColor
                        visible: volumeSlider.visible || micSlider.visible || brightnessSlider.visible

                        ColumnLayout {
                            id: slidersCol
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 8

                            SliderRow {
                                id: volumeSlider
                                visible: controlCenter.settings.showVolume && audioOutput.available
                                glyph: audioOutput.muted ? "\ue74f" : "\ue995"
                                value: audioOutput.volume
                                muted: audioOutput.muted
                                onSliderMoved: nextValue => controlCenter.setOutputVolume(nextValue)
                                onMuteClicked: controlCenter.setOutputMuted(!audioOutput.muted)
                            }

                            SliderRow {
                                id: micSlider
                                visible: controlCenter.settings.showMicrophone && audioInput.available
                                glyph: audioInput.muted ? "\uf781" : "\ue720"
                                value: audioInput.volume
                                muted: audioInput.muted
                                onSliderMoved: nextValue => controlCenter.setInputVolume(nextValue)
                                onMuteClicked: controlCenter.setInputMuted(!audioInput.muted)
                            }

                            SliderRow {
                                id: brightnessSlider
                                visible: controlCenter.settings.showBrightness && brightness.available
                                glyph: "\ue706"
                                value: Math.max(0, brightness.brightness)
                                canMute: false
                                onSliderMoved: nextValue => controlCenter.setBrightness(nextValue)
                            }
                        }
                    }
                }
            }
        }
    }
}
