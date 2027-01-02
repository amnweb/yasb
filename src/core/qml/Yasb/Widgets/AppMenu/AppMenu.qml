pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: appMenu

    component Settings: QtObject {
        required property Theme theme

        property int maxTopLevelItems: 6
        property bool hideWhenEmpty: true
        property bool showAppNameFirst: true
        property int itemSpacing: 10
        property int maxTitleWidth: 140
        property list<string> excludedProcesses: []

        property color textColor: theme.colors.text
        property color activeColor: theme.colors.accent
        property font font

        property int popupWidth: 240
        property string popupAlignment: "left"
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
        property font popupTitleFont
        popupTitleFont.family: theme.popup.font.family
        popupTitleFont.pixelSize: 14
        popupTitleFont.weight: 600

        property int menuWidth: 190
        property color menuColor: theme.menu.background
        property color menuBorderColor: theme.menu.border
        property color menuTextColor: theme.colors.text
        property real menuRadius: theme.menu.radius
        property font menuFont: theme.menu.font
        property int menuOpenDuration: theme.menu.openDuration
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: appMenu.theme
    }

    readonly property string edge: bar.edge
    readonly property QtObject service: appMenu.bar.context
        ? appMenu.bar.context.createService("AppMenuService", appMenu)
        : Environment.createService("AppMenuService", appMenu)

    readonly property bool hasContent: service.appName !== "" || service.items.length > 0
    property var activeMenuChildren: []
    property int openMenuIndex: -1

    function placePopup() {
        popup.place(appMenu, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
        } else {
            placePopup()
            popup.open()
        }
    }

    function openTopMenu(index: int, button: Item, children: var) {
        if (topMenu.visible && openMenuIndex === index) {
            topMenu.close()
            return
        }
        openMenuIndex = index
        activeMenuChildren = Array.isArray(children) ? children : []
        if (activeMenuChildren.length === 0)
            return
        topMenu.popup(button, 0, button.height)
    }

    visible: !settings.hideWhenEmpty || hasContent
    implicitWidth: visible ? barRow.implicitWidth : 0
    implicitHeight: visible ? barRow.implicitHeight : 0
    activeFocusOnTab: visible
    Accessible.role: Accessible.MenuBar
    Accessible.name: service.appName || qsTr("App Menu")

    Component.onDestruction: {
        topMenu.close()
        popup.hide()
    }

    Binding { target: appMenu.service; property: "objectName"; value: "service" }
    Binding { target: appMenu.service; property: "maxTopLevelItems"; value: appMenu.settings.maxTopLevelItems }
    Binding { target: appMenu.service; property: "excludedProcesses"; value: appMenu.settings.excludedProcesses }
    Binding {
        target: appMenu.service
        property: "active"
        value: appMenu.Window.window ? appMenu.Window.window.visible : true
    }

    Connections {
        target: appMenu.Window.window
        function onVisibleChanged() {
            if (!appMenu.Window.window?.visible) {
                topMenu.close()
                popup.hide()
            }
        }
        function onXChanged() { if (popup.visible) appMenu.placePopup() }
        function onYChanged() { if (popup.visible) appMenu.placePopup() }
    }

    Connections {
        target: popup
        function onHeightChanged() { if (popup.visible) appMenu.placePopup() }
    }

    Row {
        id: barRow

        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: appMenu.settings.itemSpacing

        Label {
            id: appLabel

            anchors.verticalCenter: parent.verticalCenter
            visible: !appMenu.bar.vertical && appMenu.settings.showAppNameFirst && appMenu.service.appName !== ""
            text: appMenu.service.appName
            textFormat: Text.PlainText
            width: Math.min(implicitWidth, appMenu.settings.maxTitleWidth)
            elide: Text.ElideRight
            color: appMenu.settings.textColor
            font {
                family: appMenu.settings.font.family || appMenu.theme.bar.font.family
                pixelSize: appMenu.settings.font.pixelSize > 0 ? appMenu.settings.font.pixelSize : appMenu.theme.bar.font.pixelSize
                weight: Font.DemiBold
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: appMenu.togglePopup()
            }
        }

        Repeater {
            model: appMenu.bar.vertical ? [] : appMenu.service.items

            delegate: Item {
                id: menuBtn

                required property int index
                required property var modelData

                readonly property bool isOpen: topMenu.visible && appMenu.openMenuIndex === index
                implicitWidth: Math.min(btnLabel.implicitWidth + 8, appMenu.settings.maxTitleWidth)
                implicitHeight: barRow.height

                Rectangle {
                    anchors.fill: parent
                    anchors.topMargin: 2
                    anchors.bottomMargin: 2
                    radius: 4
                    color: menuBtn.isOpen || btnArea.containsMouse ? appMenu.settings.popupHoverColor : "transparent"
                }

                Label {
                    id: btnLabel

                    anchors.centerIn: parent
                    width: Math.min(implicitWidth, appMenu.settings.maxTitleWidth - 8)
                    text: String(menuBtn.modelData?.title || "")
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    color: menuBtn.isOpen ? appMenu.settings.activeColor : appMenu.settings.textColor
                    font: appMenu.settings.font
                }

                MouseArea {
                    id: btnArea

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: appMenu.openTopMenu(menuBtn.index, menuBtn, menuBtn.modelData?.children)
                }
            }
        }
    }

    Menu {
        id: topMenu

        popupType: Popup.Window
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        onAboutToShow: contentItem.Window.window?.raise()
        onClosed: appMenu.openMenuIndex = -1
        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: appMenu.settings.menuOpenDuration; easing.type: Easing.OutCubic }
        }
        topInset: 0
        leftInset: 0
        rightInset: 0
        bottomInset: 0
        font: appMenu.settings.menuFont
        palette.active.text: appMenu.settings.menuTextColor
        palette.inactive.text: appMenu.settings.menuTextColor

        background: Rectangle {
            implicitWidth: appMenu.settings.menuWidth
            radius: appMenu.settings.menuRadius
            color: appMenu.settings.menuColor
            border.color: appMenu.settings.menuBorderColor
        }

        Instantiator {
            model: appMenu.activeMenuChildren

            delegate: MenuItem {
                required property var modelData

                text: String(modelData?.title || "")
                onTriggered: appMenu.service.invokeCommand(Number(modelData?.commandId || 0))
            }

            onObjectAdded: (index, object) => topMenu.insertItem(index, object)
            onObjectRemoved: (_index, object) => topMenu.removeItem(object)
        }
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        title: appMenu.service.appName || "App Menu"
        width: appMenu.settings.popupWidth
        height: popupContent.implicitHeight
        anchor: appMenu
        font: appMenu.settings.popupFont
        theme: appMenu.theme
        backdropItem: surface
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: appMenu.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: appMenu.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }

        Rectangle {
            id: surface

            anchors.fill: parent
            radius: appMenu.settings.popupRadius
            color: appMenu.settings.popupColor
            border.width: 1
            border.color: appMenu.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.9 + popup.reveal * 0.1
            transformOrigin: appMenu.edge === "bottom" ? Item.Bottom
                : appMenu.edge === "left" ? Item.Left
                : appMenu.edge === "right" ? Item.Right : Item.Top

            ColumnLayout {
                id: popupContent

                width: parent.width
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 14

                    Text {
                        Layout.fillWidth: true
                        text: appMenu.service.appName || qsTr("No active window")
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: appMenu.settings.popupTextColor
                        font: appMenu.settings.popupTitleFont
                    }

                    Text {
                        text: qsTr("%1 menus").arg(appMenu.service.items.length)
                        textFormat: Text.PlainText
                        color: appMenu.settings.popupSecondaryTextColor
                        font: appMenu.settings.popupFont
                    }
                }
            }
        }
    }
}
