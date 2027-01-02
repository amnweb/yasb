pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    // Don't name this language, because the ID would hide the language property of KeyboardLanguage
    id: languageWidget

    component PopupIcons: QtObject {
        property string layout
        property string open
    }

    component Settings: QtObject {
        required property Theme theme

        // Placeholders: {lang[language_code]} {lang[iso_language_code]} {lang[country_code]} {lang[full_name]}
        // {lang[native_country_name]} {lang[native_lang_name]} {lang[layout_name]} {lang[full_layout_name]}
        // {lang[layout_country_name]}. Right-click switches to the alternative label.
        property string label: "{lang[language_code]}-{lang[country_code]}"
        property string alternateLabel: "{lang[full_name]}"
        // How often to check the language and Caps Lock, in milliseconds
        property int updateInterval: 1000
        // Icon before the text, using iconFont. Leave it empty for no icon.
        property string icon: "\ue765"
        property int iconSize: theme.bar.iconFont.pixelSize
        // Color of the label and icon while Caps Lock is on
        property color capsLockColor: textColor
        property int popupWidth: 284
        // Alignment of the popup with the widget: left, center or right. On a vertical bar: top, center or bottom.
        property string popupAlignment: "center"
        // Show popupIcons.layout for each layout. If this is off, show its language code.
        property bool showLayoutIcon: true
        // Text on the bar. By default it uses the color of the theme and the font of the bar. Properties set in font
        // override the bar's font.
        property color textColor: theme.colors.text
        property font font
        // Icons use the icon font of the theme. Properties set here override it.
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
        // The popup. Defaults to the colors of the theme.
        property color popupColor: theme.popup.background
        property color popupBorderColor: theme.popup.border
        property real popupRadius: theme.popup.radius
        property real popupGap: theme.popup.gap
        // Text in the popup. By default it uses the font family of the theme.
        property font popupFont
        popupFont.family: theme.popup.font.family
        popupFont.pixelSize: 13
        property font popupSmallFont
        popupSmallFont.family: theme.popup.font.family
        popupSmallFont.pixelSize: 12
        property int popupOpenDuration: theme.popup.openDuration
        property int popupCloseDuration: theme.popup.closeDuration
        property color accentColor: theme.colors.accent
        property color popupTextColor: theme.colors.text
        property color popupSecondaryBackgroundColor: theme.colors.backgroundSecondary
        property color popupDividerColor: theme.colors.divider
        property color popupSecondaryTextColor: theme.colors.textSecondary
        property color popupHoverColor: theme.colors.hover
        property color popupSelectedColor: theme.colors.selected
        property font popupTitleFont
        popupTitleFont.family: theme.popup.font.family
        popupTitleFont.pixelSize: 16
        popupTitleFont.weight: 600
        readonly property PopupIcons popupIcons: PopupIcons {
            layout: "\ue765"
            open: "\ue76c"
        }
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
        // Sizes of the icon for each layout (or its code, for example EN, if showLayoutIcon is off) and of the arrow in
        // the settings link
        property int layoutIconSize: 18
        property font codeFont
        codeFont.family: theme.popup.font.family
        codeFont.pixelSize: 12
        codeFont.weight: 600
        property int footerIconSize: 10
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: languageWidget.theme
    }

    property bool showAlternate: false

    readonly property bool dark: theme.dark
    readonly property string edge: bar.edge

    readonly property var lang: keyboard.language
    readonly property color labelColor: keyboard.capsLock ? settings.capsLockColor : settings.textColor
    readonly property string text: format(showAlternate ? settings.alternateLabel : settings.label)

    function format(template: string): string {
        return template.replace(/\{lang\[(\w+)\]\}/g, (match, key) => lang[key] ?? match)
    }

    function placePopup() {
        popup.place(languageWidget, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible)
            popup.close()
        else {
            // Remember the active window before the popup takes the focus
            keyboard.rememberWindow()
            keyboard.refresh()
            placePopup()
            popup.open()
        }
    }

    function choose(id: string) {
        popup.close()
        keyboard.activate(id)
    }

    implicitWidth: row.implicitWidth
    implicitHeight: row.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: `Input language ${lang.full_name ?? ""}${keyboard.capsLock ? ", caps lock on" : ""}`
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()

    Component.onDestruction: popup.hide()

    KeyboardLanguage {
        id: keyboard

        updateInterval: languageWidget.settings.updateInterval
    }

    Connections {
        target: languageWidget.Window.window
        function onVisibleChanged() {
            if (!languageWidget.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) languageWidget.placePopup() }
        function onYChanged() { if (popup.visible) languageWidget.placePopup() }
    }

    Connections {
        target: popup
        function onHeightChanged() { if (popup.visible) languageWidget.placePopup() }
    }

    Row {
        id: row

        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 4

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            visible: languageWidget.settings.icon !== ""
            text: languageWidget.settings.icon
            color: languageWidget.labelColor
            font.family: languageWidget.settings.iconFont.family
            font.weight: languageWidget.settings.iconFont.weight
            font.variableAxes: languageWidget.settings.iconFont.variableAxes
            font.pixelSize: languageWidget.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && (!languageWidget.bar.vertical || languageWidget.settings.icon === "")
            text: languageWidget.text
            textFormat: Text.PlainText
            color: languageWidget.labelColor
            font: languageWidget.settings.font
        }
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            if (mouse.button === Qt.LeftButton)
                languageWidget.togglePopup()
            else
                languageWidget.showAlternate = !languageWidget.showAlternate
        }
    }

    BackdropPopup {
        id: popup
        property real reveal: 0
        objectName: "popup"
        title: "Keyboard layouts"
        width: languageWidget.settings.popupWidth
        height: column.implicitHeight
        anchor: languageWidget
        font: languageWidget.settings.popupFont
        theme: languageWidget.theme
        backdropItem: surface
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: languageWidget.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: languageWidget.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: { if (!visible) reveal = 0 }

        Rectangle {
            id: surface
            anchors.fill: parent
            radius: languageWidget.settings.popupRadius
            color: languageWidget.settings.popupColor
            border.width: 1
            border.color: languageWidget.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: languageWidget.edge === "bottom" ? Item.Bottom : languageWidget.edge === "left" ? Item.Left
                : languageWidget.edge === "right" ? Item.Right : Item.Top

            ColumnLayout {
                id: column
                width: parent.width
                spacing: 0

                Text {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.topMargin: 12
                    Layout.bottomMargin: 10
                    text: "Keyboard layouts"
                    font: languageWidget.settings.popupTitleFont
                    color: languageWidget.settings.popupTextColor
                }
                // The line below the header
                Rectangle {
                    Layout.fillWidth: true
                    Layout.bottomMargin: 8
                    implicitHeight: 1
                    color: languageWidget.settings.popupDividerColor
                }

                Text {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.bottomMargin: 8
                    visible: keyboard.layouts.length === 0
                    text: "No keyboard layouts"
                    color: languageWidget.settings.popupSecondaryTextColor
                    font: languageWidget.settings.popupFont
                }

                Column {
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    Layout.rightMargin: 8
                    Layout.bottomMargin: 8
                    spacing: 2

                    Repeater {
                        model: keyboard.layouts
                        delegate: Rectangle {
                            id: item

                            required property var modelData

                            objectName: "layout"
                            width: parent.width
                            height: 52
                            radius: 4
                            color: modelData.current ? languageWidget.settings.popupSelectedColor : itemArea.containsMouse ? languageWidget.settings.popupHoverColor : "transparent"
                            Accessible.role: Accessible.RadioButton
                            Accessible.name: `${modelData.name}, ${modelData.layout}`
                            Accessible.checked: modelData.current
                            Accessible.onPressAction: languageWidget.choose(modelData.id)

                            // Marks the current layout, like in the menu of Windows
                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 3
                                height: 16
                                radius: 1.5
                                visible: item.modelData.current
                                color: languageWidget.settings.accentColor
                            }

                            Text {
                                x: 14
                                width: 36
                                anchors.verticalCenter: parent.verticalCenter
                                text: languageWidget.settings.showLayoutIcon ? languageWidget.settings.popupIcons.layout : item.modelData.code
                                textFormat: Text.PlainText
                                color: languageWidget.settings.popupTextColor
                                opacity: item.modelData.current ? 1 : 0.75
                                font.family: languageWidget.settings.showLayoutIcon ? languageWidget.settings.popupIconFont.family : languageWidget.settings.codeFont.family
                                font.weight: languageWidget.settings.showLayoutIcon ? languageWidget.settings.popupIconFont.weight : languageWidget.settings.codeFont.weight
                                font.pixelSize: languageWidget.settings.showLayoutIcon ? languageWidget.settings.layoutIconSize : languageWidget.settings.codeFont.pixelSize
                            }

                            Column {
                                x: 56
                                width: parent.width - 66
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 2

                                Text {
                                    width: parent.width
                                    text: item.modelData.name
                                    textFormat: Text.PlainText
                                    elide: Text.ElideRight
                                    color: languageWidget.settings.popupTextColor
                                    font: languageWidget.settings.popupFont
                                }

                                Text {
                                    width: parent.width
                                    text: item.modelData.layout
                                    textFormat: Text.PlainText
                                    elide: Text.ElideRight
                                    color: languageWidget.settings.popupSecondaryTextColor
                                    font: languageWidget.settings.popupSmallFont
                                }
                            }

                            MouseArea {
                                id: itemArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: languageWidget.choose(item.modelData.id)
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 1
                    Layout.rightMargin: 1
                    Layout.bottomMargin: 1
                    implicitHeight: 40
                    bottomLeftRadius: languageWidget.settings.popupRadius - 1
                    bottomRightRadius: languageWidget.settings.popupRadius - 1
                    color: footerArea.containsMouse ? Qt.tint(languageWidget.settings.popupSecondaryBackgroundColor, languageWidget.settings.popupHoverColor) : languageWidget.settings.popupSecondaryBackgroundColor
                    Accessible.role: Accessible.Link
                    Accessible.name: "More keyboard settings"
                    Accessible.onPressAction: {
                        Qt.openUrlExternally("ms-settings:regionlanguage")
                        popup.close()
                    }

                    Rectangle {
                        width: parent.width
                        height: 1
                        color: languageWidget.settings.popupDividerColor
                    }

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 15
                        anchors.verticalCenter: parent.verticalCenter
                        text: "More keyboard settings"
                        color: footerArea.containsMouse ? languageWidget.settings.popupTextColor : languageWidget.settings.popupSecondaryTextColor
                        font: languageWidget.settings.popupSmallFont
                    }

                    Text {
                        anchors.right: parent.right
                        anchors.rightMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        text: languageWidget.settings.popupIcons.open
                        color: languageWidget.settings.popupTextColor
                        opacity: footerArea.containsMouse ? 1 : 0.75
                        font.family: languageWidget.settings.popupIconFont.family
                        font.weight: languageWidget.settings.popupIconFont.weight
                        font.variableAxes: languageWidget.settings.popupIconFont.variableAxes
                        font.pixelSize: languageWidget.settings.footerIconSize
                    }

                    MouseArea {
                        id: footerArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            Qt.openUrlExternally("ms-settings:regionlanguage")
                            popup.close()
                        }
                    }
                }
            }
        }
    }
}
