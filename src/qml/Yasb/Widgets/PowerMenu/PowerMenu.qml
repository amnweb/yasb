pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import QtQuick.Templates as T
import Yasb
import Yasb.Bar
import Yasb.Themes

Item {
    id: powerMenu

    component PopupIcons: QtObject {
        property string user
        property string lock
        property string signout
        property string sleep
        property string hibernate
        property string restart
        property string shutdown
        property string forceRestart
        property string forceShutdown
    }

    component Settings: QtObject {
        required property Theme theme

        // Icon on the bar, using iconFont and the text color
        property string icon: "\ue7e8"
        property int iconSize: theme.bar.iconFont.pixelSize
        // The buttons in their order. The icon of each action comes from popupIcons. Actions: lock, signout, sleep,
        // hibernate, restart, shutdown, force_restart, force_shutdown.
        property var buttons: [
            { action: "lock", label: qsTr("Lock") },
            { action: "signout", label: qsTr("Sign out") },
            { action: "sleep", label: qsTr("Sleep") },
            { action: "restart", label: qsTr("Restart") },
            { action: "shutdown", label: qsTr("Shut down") }
        ]
        // Show your picture, name, email and account type above the buttons
        property bool showUser: true
        property int avatarSize: 96
        property bool showUptime: true
        // How much the screen is dimmed behind the menu, from 0 to 1. If the bar has a backdrop, the screen is also
        // blurred.
        property real dim: 0.4
        // Duration of the fade animations in milliseconds
        property int animationDuration: 200
        // Icon on the bar. Defaults to the text color of the theme.
        property color textColor: theme.colors.text
        // Text and icons on the full-screen menu. It always has a dark background.
        property color menuColor: "#ffffff"
        // Icons use the icon font of the theme. Properties set here override it.
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
        // Fonts for the name, the email and account type, the icon and text of the buttons, and the uptime. By default
        // they use the popup font family of the theme.
        property font userNameFont
        userNameFont.family: theme.popup.font.family
        userNameFont.pixelSize: 32
        userNameFont.weight: 600
        property font emailFont
        emailFont.family: theme.popup.font.family
        emailFont.pixelSize: 13
        emailFont.weight: 600
        property font accountTypeFont
        accountTypeFont.family: theme.popup.font.family
        accountTypeFont.pixelSize: 11
        accountTypeFont.weight: 600
        property int buttonIconSize: 24
        property font buttonFont
        buttonFont.family: theme.popup.font.family
        buttonFont.pixelSize: 13
        buttonFont.weight: 600
        property font uptimeFont
        uptimeFont.family: theme.popup.font.family
        uptimeFont.pixelSize: 12
        readonly property PopupIcons popupIcons: PopupIcons {
            // Shown if you have no profile picture
            user: "\ue77b"
            lock: "\ue72e"
            signout: "\uf3b1"
            sleep: "\ue708"
            restart: "\ue777"
            shutdown: "\ue7e8"
        }
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: powerMenu.theme
    }

    readonly property bool dark: theme.dark

    // Keeps a reference, so that the garbage collector doesn't destroy the open menu
    property Window opened: null

    implicitWidth: settings.iconSize
    implicitHeight: settings.iconSize
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Power menu")
    Accessible.onPressAction: open()

    function open() {
        if (opened)
            return
        const screen = powerMenu.Screen
        opened = overlay.createObject(null, {
            area: Qt.rect(screen.virtualX, screen.virtualY, screen.width, screen.height)
        })
    }

    // The icon of force_restart is popupIcons.forceRestart
    function buttonIcon(action: string): string {
        return settings.popupIcons[action.replace(/_(\w)/g, (match, letter) => letter.toUpperCase())] ?? ""
    }

    function uptimeText(seconds: int): string {
        const days = Math.floor(seconds / 86400)
        const hours = Math.floor(seconds % 86400 / 3600)
        const minutes = Math.floor(seconds % 3600 / 60)
        if (days > 0)
            return qsTr("Up %1 d %2 h").arg(days).arg(hours)
        if (hours > 0)
            return qsTr("Up %1 h %2 min").arg(hours).arg(minutes)
        return qsTr("Up %1 min").arg(minutes)
    }

    PowerSession {
        id: power
    }

    User {
        id: user
    }

    Text {
        anchors.centerIn: parent
        text: powerMenu.settings.icon
        color: powerMenu.settings.textColor
        font.family: powerMenu.settings.iconFont.family
        font.weight: powerMenu.settings.iconFont.weight
        font.variableAxes: powerMenu.settings.iconFont.variableAxes
        font.pixelSize: powerMenu.settings.iconSize
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: powerMenu.open()
    }

    Component {
        id: overlay

        Window {
            id: window

            required property rect area
            property real reveal: 0
            // The action that runs after the menu has faded out. Empty if the menu is only closed.
            property string pending: ""

            function dismiss(action: string) {
                if (fadeOut.running)
                    return
                pending = action
                fadeIn.stop()
                fadeOut.start()
            }

            flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
            color: "transparent"
            x: area.x
            y: area.y
            width: area.width
            height: area.height

            Component.onCompleted: {
                power.refresh()
                visible = true
                requestActivate()
                fadeIn.start()
            }

            onActiveChanged: {
                if (!active)
                    dismiss("")
            }

            onVisibleChanged: {
                if (visible)
                    return
                // Reset this immediately, so that the menu can be opened again before the old window is deleted
                powerMenu.opened = null
                destroy()
            }

            NumberAnimation {
                id: fadeIn

                target: window
                property: "reveal"
                to: 1
                duration: powerMenu.settings.animationDuration
                easing.type: Easing.OutCubic
            }

            SequentialAnimation {
                id: fadeOut

                NumberAnimation {
                    target: window
                    property: "reveal"
                    to: 0
                    duration: powerMenu.settings.animationDuration
                    easing.type: Easing.InCubic
                }

                ScriptAction {
                    script: {
                        const action = window.pending
                        window.close()
                        if (action)
                            power.run(action)
                    }
                }
            }

            // If the bar has a backdrop, the background is blurred like in the popups. It fades together with the menu.
            Backdrop {
                bar: powerMenu.Window.window
                item: shade
            }

            Rectangle {
                id: shade

                anchors.fill: parent
                color: Qt.alpha("#000000", powerMenu.settings.dim)
                opacity: window.reveal
            }

            // A click outside of the buttons closes the menu
            MouseArea {
                anchors.fill: parent
                onClicked: window.dismiss("")
            }

            FocusScope {
                anchors.fill: parent
                focus: true
                Keys.onEscapePressed: window.dismiss("")

                Column {
                    anchors.centerIn: parent
                    spacing: 48
                    opacity: window.reveal
                    scale: 0.86 + 0.14 * window.reveal

                    Column {
                        anchors.horizontalCenter: parent.horizontalCenter
                        visible: powerMenu.settings.showUser
                        spacing: 6

                        Item {
                            id: avatar

                            anchors.horizontalCenter: parent.horizontalCenter
                            width: powerMenu.settings.avatarSize
                            height: powerMenu.settings.avatarSize

                            Rectangle {
                                anchors.fill: parent
                                radius: width / 2
                                color: Qt.alpha(powerMenu.settings.menuColor, 0.1)
                                border.color: Qt.alpha(powerMenu.settings.menuColor, 0.2)
                                visible: picture.status !== Image.Ready

                                Text {
                                    anchors.centerIn: parent
                                    text: powerMenu.settings.popupIcons.user
                                    color: powerMenu.settings.menuColor
                                    font.family: powerMenu.settings.popupIconFont.family
                                    font.weight: powerMenu.settings.popupIconFont.weight
                                    font.variableAxes: powerMenu.settings.popupIconFont.variableAxes
                                    font.pixelSize: Math.round(powerMenu.settings.avatarSize * 0.4)
                                }
                            }

                            Item {
                                anchors.fill: parent
                                visible: picture.status === Image.Ready
                                layer.enabled: visible
                                layer.effect: MultiEffect {
                                    maskEnabled: true
                                    maskSource: circle
                                    maskThresholdMin: 0.5
                                    maskSpreadAtMin: 1
                                }

                                Image {
                                    id: picture

                                    anchors.fill: parent
                                    source: user.picture
                                    sourceSize: Qt.size(powerMenu.settings.avatarSize * 2, powerMenu.settings.avatarSize * 2)
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: true
                                }

                                Rectangle {
                                    id: circle

                                    anchors.fill: parent
                                    radius: width / 2
                                    visible: false
                                    layer.enabled: true
                                }
                            }
                        }

                        Item {
                            width: 1
                            height: 8
                        }

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: user.name
                            color: powerMenu.settings.menuColor
                            font: powerMenu.settings.userNameFont
                        }

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            visible: text !== ""
                            text: user.email
                            color: Qt.alpha(powerMenu.settings.menuColor, 0.7)
                            font: powerMenu.settings.emailFont
                        }

                        Rectangle {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: accountLabel.implicitWidth + 16
                            height: accountLabel.implicitHeight + 6
                            radius: height / 2
                            color: Qt.alpha(powerMenu.settings.menuColor, 0.12)

                            Text {
                                id: accountLabel

                                anchors.centerIn: parent
                                text: user.accountType
                                color: Qt.alpha(powerMenu.settings.menuColor, 0.85)
                                font: powerMenu.settings.accountTypeFont
                            }
                        }
                    }

                    Row {
                        id: actions

                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: 16

                        Repeater {
                            model: powerMenu.settings.buttons

                            T.AbstractButton {
                                id: button

                                required property var modelData
                                required property int index

                                objectName: `power-${modelData.action}`
                                width: 88
                                height: 100
                                focus: index === 0
                                text: modelData.label ?? modelData.action
                                Accessible.name: text
                                onClicked: window.dismiss(modelData.action)
                                Keys.onReturnPressed: clicked()
                                Keys.onEnterPressed: clicked()
                                Keys.onRightPressed: nextItemInFocusChain(true)?.forceActiveFocus(Qt.TabFocusReason)
                                Keys.onLeftPressed: nextItemInFocusChain(false)?.forceActiveFocus(Qt.BacktabFocusReason)

                                contentItem: Item {
                                    Rectangle {
                                        id: disc

                                        anchors.horizontalCenter: parent.horizontalCenter
                                        width: 88
                                        height: 88
                                        radius: 44
                                        color: Qt.alpha(powerMenu.settings.menuColor, button.pressed ? 0.24
                                            : button.hovered || button.visualFocus ? 0.18 : 0.08)
                                        border.width: button.visualFocus ? 2 : 1
                                        border.color: Qt.alpha(powerMenu.settings.menuColor, button.visualFocus ? 0.28 : 0.014)

                                        Text {
                                            anchors.centerIn: parent
                                            text: powerMenu.buttonIcon(button.modelData.action)
                                            color: powerMenu.settings.menuColor
                                            font.family: powerMenu.settings.popupIconFont.family
                                            font.weight: powerMenu.settings.popupIconFont.weight
                                            font.variableAxes: powerMenu.settings.popupIconFont.variableAxes
                                            font.pixelSize: powerMenu.settings.buttonIconSize
                                        }
                                    }

                                    Text {
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        anchors.top: disc.bottom
                                        anchors.topMargin: 10
                                        text: button.text
                                        color: powerMenu.settings.menuColor
                                        font: powerMenu.settings.buttonFont
                                    }
                                }
                            }
                        }
                    }
                }

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 48
                    visible: powerMenu.settings.showUptime
                    opacity: window.reveal
                    text: powerMenu.uptimeText(power.uptime)
                    color: Qt.alpha(powerMenu.settings.menuColor, 0.7)
                    font: powerMenu.settings.uptimeFont
                }
            }
        }
    }
}
