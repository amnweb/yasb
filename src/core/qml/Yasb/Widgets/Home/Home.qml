pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: home

    component PopupIcons: QtObject {
        property string user
        property string folder
        property string settings
        property string taskManager
        property string about
        property string lock
        property string signout
        property string sleep
        property string restart
        property string shutdown
    }

    component Settings: QtObject {
        required property Theme theme

        property string icon: "\ue71a"
        property string label: ""
        property int iconSize: theme.bar.iconFont.pixelSize
        property bool tooltip: true
        property string hotkey: ""
        property int popupWidth: 280
        property string popupAlignment: "left"
        property bool showUser: true
        property int avatarSize: 40
        property bool systemMenu: true
        property bool powerMenu: true
        property var folders: [
            { label: qsTr("Home"), icon: "\ue80f", path: "%USERPROFILE%" },
            { label: qsTr("Documents"), icon: "\ue8a5", path: "%USERPROFILE%\\Documents" },
            { label: qsTr("Downloads"), icon: "\ue896", path: "%USERPROFILE%\\Downloads" },
            { label: qsTr("Pictures"), icon: "\ue8b9", path: "%USERPROFILE%\\Pictures" }
        ]
        property var systemItems: [
            { label: qsTr("Settings"), icon: "\ue713", command: "ms-settings:" },
            { label: qsTr("Task Manager"), icon: "\ue9d9", command: "taskmgr" },
            { label: qsTr("About This PC"), icon: "\ue946", command: "winver" }
        ]
        property var powerActions: [
            { action: "lock", label: qsTr("Lock"), icon: "\ue72e" },
            { action: "signout", label: qsTr("Sign out"), icon: "\uf3b1" },
            { action: "sleep", label: qsTr("Sleep"), icon: "\ue708" },
            { action: "restart", label: qsTr("Restart"), icon: "\ue777" },
            { action: "shutdown", label: qsTr("Shut down"), icon: "\ue7e8" }
        ]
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
        property color popupDividerColor: theme.colors.divider
        property color popupHoverColor: theme.colors.hover
        property color popupControlColor: theme.colors.control
        property color popupControlHoverColor: theme.colors.controlHover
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
        popupTitleFont.pixelSize: 14
        popupTitleFont.weight: 600
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
        property int popupIconSize: 15
        readonly property PopupIcons popupIcons: PopupIcons {
            user: "\ue77b"
            folder: "\ue8b7"
            settings: "\ue713"
            taskManager: "\ue9d9"
            about: "\ue946"
            lock: "\ue72e"
            signout: "\uf3b1"
            sleep: "\ue708"
            restart: "\ue777"
            shutdown: "\ue7e8"
        }
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: home.theme
    }

    readonly property bool dark: theme.dark
    readonly property string edge: bar.edge

    function placePopup() {
        popup.place(home, edge, settings.popupGap, settings.popupAlignment)
    }

    function openPopup() {
        if (popup.visible)
            return
        placePopup()
        popup.open()
    }

    function closePopup() {
        popup.close()
    }

    function togglePopup() {
        if (popup.visible)
            popup.close()
        else
            openPopup()
    }

    function launch(command) {
        if (!command || (Array.isArray(command) && command.length === 0))
            return
        launcher.command = command
        launcher.start()
        popup.close()
    }

    implicitWidth: row.implicitWidth
    implicitHeight: row.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: settings.label || qsTr("Home")
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()

    Component.onDestruction: popup.hide()

    User { id: user }
    PowerSession { id: power }
    Process { id: launcher }

    Hotkey {
        keys: home.settings.hotkey
        onActivated: home.togglePopup()
    }

    Connections {
        target: home.Window.window

        function onVisibleChanged() {
            if (!home.Window.window?.visible)
                popup.hide()
        }

        function onXChanged() {
            if (popup.visible)
                home.placePopup()
        }

        function onYChanged() {
            if (popup.visible)
                home.placePopup()
        }
    }

    Connections {
        target: popup

        function onHeightChanged() {
            if (popup.visible)
                home.placePopup()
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
            visible: text !== ""
            text: home.settings.icon
            color: home.settings.textColor
            font.family: home.settings.iconFont.family
            font.weight: home.settings.iconFont.weight
            font.variableAxes: home.settings.iconFont.variableAxes
            font.pixelSize: home.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && !home.bar.vertical
            text: home.settings.label
            textFormat: Text.PlainText
            color: home.settings.textColor
            font: home.settings.font
        }
    }

    MouseArea {
        id: area

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: home.togglePopup()
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: home.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: qsTr("Home")
        x: home.edge === "left" ? home.width + 6 : home.edge === "right" ? -implicitWidth - 6 : (home.width - implicitWidth) / 2
        y: home.bar.vertical ? (home.height - implicitHeight) / 2 : home.edge === "bottom" ? -implicitHeight - 6 : home.height + 6
    }

    component MenuRow: Rectangle {
        id: menuRow

        property string iconGlyph: ""
        property string titleText: ""
        signal triggered

        function trigger() {
            triggered()
        }

        Layout.fillWidth: true
        implicitHeight: 34
        radius: 6
        color: rowArea.containsMouse ? home.settings.popupHoverColor : "transparent"
        Accessible.role: Accessible.Button
        Accessible.name: titleText
        Accessible.onPressAction: menuRow.triggered()

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            spacing: 10

            Text {
                text: menuRow.iconGlyph
                textFormat: Text.PlainText
                color: home.settings.popupSecondaryTextColor
                font.family: home.settings.popupIconFont.family
                font.weight: home.settings.popupIconFont.weight
                font.variableAxes: home.settings.popupIconFont.variableAxes
                font.pixelSize: home.settings.popupIconSize
                visible: text !== ""
            }

            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: menuRow.titleText
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: home.settings.popupTextColor
                font: home.settings.popupFont
            }
        }

        MouseArea {
            id: rowArea

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: menuRow.triggered()
        }
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        objectName: "popup"
        title: qsTr("Home")
        width: home.settings.popupWidth
        height: home.Screen.desktopAvailableHeight > 40
            ? Math.min(popupContent.implicitHeight, home.Screen.desktopAvailableHeight - 40)
            : popupContent.implicitHeight
        anchor: home
        font: home.settings.popupFont
        theme: home.theme
        backdropItem: surface
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: home.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: home.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }

        Rectangle {
            id: surface

            anchors.fill: parent
            radius: home.settings.popupRadius
            color: home.settings.popupColor
            border.width: 1
            border.color: home.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.92 + popup.reveal * 0.08
            clip: true

            ColumnLayout {
                id: popupContent

                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 0

                // User account header
                RowLayout {
                    objectName: "userHeader"
                    Layout.fillWidth: true
                    Layout.margins: 14
                    spacing: 12
                    visible: home.settings.showUser

                    Rectangle {
                        Layout.preferredWidth: home.settings.avatarSize
                        Layout.preferredHeight: home.settings.avatarSize
                        radius: home.settings.avatarSize / 2
                        color: home.settings.popupCardColor
                        border.width: 1
                        border.color: home.settings.popupCardBorderColor
                        clip: true

                        Image {
                            id: avatarImage
                            anchors.fill: parent
                            asynchronous: true
                            sourceSize.width: home.settings.avatarSize
                            sourceSize.height: home.settings.avatarSize
                            source: home.settings.showUser && popup.visible ? user.picture : ""
                            fillMode: Image.PreserveAspectCrop
                            visible: status === Image.Ready
                        }

                        Text {
                            anchors.centerIn: parent
                            visible: avatarImage.status !== Image.Ready
                            text: home.settings.popupIcons.user
                            color: home.settings.popupSecondaryTextColor
                            font.family: home.settings.popupIconFont.family
                            font.weight: home.settings.popupIconFont.weight
                            font.variableAxes: home.settings.popupIconFont.variableAxes
                            font.pixelSize: Math.round(home.settings.avatarSize * 0.45)
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        spacing: 2

                        Text {
                            objectName: "userName"
                            Layout.fillWidth: true
                            text: home.settings.showUser ? (user.name || qsTr("User")) : ""
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: home.settings.popupTextColor
                            font: home.settings.popupTitleFont
                        }

                        Text {
                            objectName: "userDetail"
                            Layout.fillWidth: true
                            text: home.settings.showUser ? (user.email || user.accountType) : ""
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: home.settings.popupSecondaryTextColor
                            font: home.settings.popupSmallFont
                            visible: text !== ""
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: home.settings.popupDividerColor
                    visible: home.settings.showUser
                }

                // Quick folders
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: 8
                    spacing: 2
                    visible: (home.settings.folders ?? []).length > 0

                    Repeater {
                        model: home.settings.folders ?? []

                        delegate: MenuRow {
                            required property var modelData
                            required property int index

                            objectName: "folder-" + index
                            iconGlyph: modelData?.icon || home.settings.popupIcons.folder
                            titleText: modelData?.label || ""
                            onTriggered: {
                                const resolved = modelData?.path ? home.bar.context.resolvePath(modelData.path) : ""
                                if (resolved)
                                    home.launch(["explorer.exe", resolved])
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: home.settings.popupDividerColor
                    visible: home.settings.systemMenu && (home.settings.folders ?? []).length > 0
                }

                // System links
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: 8
                    spacing: 2
                    visible: home.settings.systemMenu && (home.settings.systemItems ?? []).length > 0

                    Repeater {
                        model: home.settings.systemItems ?? []

                        delegate: MenuRow {
                            required property var modelData
                            required property int index

                            objectName: "system-" + index
                            iconGlyph: modelData?.icon || home.settings.popupIcons.settings
                            titleText: modelData?.label || ""
                            onTriggered: home.launch(modelData?.command)
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: home.settings.popupDividerColor
                    visible: home.settings.powerMenu
                }

                // Power actions footer
                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 8
                    spacing: 4
                    visible: home.settings.powerMenu

                    Repeater {
                        model: home.settings.powerActions

                        delegate: Rectangle {
                            id: powerBtn

                            required property var modelData

                            function trigger() {
                                popup.close()
                                power.run(modelData.action)
                            }

                            objectName: "power-" + modelData.action
                            Layout.fillWidth: true
                            implicitHeight: 34
                            radius: 6
                            color: powerArea.containsMouse ? home.settings.popupHoverColor : "transparent"
                            Accessible.role: Accessible.Button
                            Accessible.name: modelData.label
                            Accessible.onPressAction: powerBtn.trigger()
                            ToolTip.visible: powerArea.containsMouse
                            ToolTip.delay: 400
                            ToolTip.text: modelData.label

                            Text {
                                anchors.centerIn: parent
                                text: modelData.icon
                                color: powerArea.containsMouse ? home.settings.popupTextColor : home.settings.popupSecondaryTextColor
                                font.family: home.settings.popupIconFont.family
                                font.weight: home.settings.popupIconFont.weight
                                font.variableAxes: home.settings.popupIconFont.variableAxes
                                font.pixelSize: home.settings.popupIconSize
                            }

                            MouseArea {
                                id: powerArea

                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: powerBtn.trigger()
                            }
                        }
                    }
                }
            }
        }
    }
}
