pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.AppWindow

// Signs in through the browser. The app never asks for a password.
Item {
    id: page

    required property Cloud cloud

    readonly property bool waiting: cloud.signInState === "waiting"

    component Panel: ColumnLayout {
        property bool shown

        anchors.top: title.bottom
        anchors.topMargin: 8
        width: parent.width
        spacing: 0
        opacity: shown ? 1 : 0
        visible: opacity > 0

        Behavior on opacity {
            NumberAnimation {
                duration: 200
            }
        }
    }

    Item {
        anchors.centerIn: parent

        anchors.verticalCenterOffset: page.waiting ? (signInPanel.height - waitingPanel.height) / 2 : 0
        width: 440
        height: signInPanel.y + signInPanel.height

        Behavior on anchors.verticalCenterOffset {
            NumberAnimation {
                duration: 300
                easing.type: Easing.OutCubic
            }
        }

        Image {
            id: logo

            anchors.horizontalCenter: parent.horizontalCenter
            width: 96
            height: 96
            source: page.cloud.iconUrl
            sourceSize: Qt.size(192, 192)
        }

        Row {
            id: title

            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: logo.bottom
            anchors.topMargin: 20
            spacing: 10

            Label {
                text: "YASB"
                font.pixelSize: 40
                font.weight: Font.Bold
            }

            Label {
                text: "Cloud"
                font.pixelSize: 40
                font.weight: Font.Light
            }
        }

        Panel {
            id: signInPanel

            shown: !page.waiting

            Label {
                Layout.fillWidth: true
                text: qsTr("Back up your bar, and get it back on any PC.")
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                color: Qt.alpha(palette.windowText, 0.7)
            }

            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: 32
                spacing: 8

                Button {
                    Layout.preferredWidth: 160
                    enabled: page.cloud.signInState === "idle"
                    highlighted: true
                    text: enabled ? qsTr("Sign in") : qsTr("Opening browser...")
                    onClicked: page.cloud.signIn()
                }

                Button {
                    Layout.preferredWidth: 160
                    text: qsTr("Create account")
                    onClicked: page.cloud.manageAccount()
                }
            }
        }

        Panel {
            id: waitingPanel

            shown: page.waiting

            Label {
                Layout.fillWidth: true
                text: qsTr("Check that your browser shows this code, then approve it there.")
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                color: Qt.alpha(palette.windowText, 0.7)
            }

            Label {
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: 24
                text: page.cloud.userCode
                font.pixelSize: 32
                font.weight: Font.Bold
                font.letterSpacing: 2
            }

            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: 8
                spacing: 8

                BusyIndicator {
                    Layout.preferredWidth: 16
                    Layout.preferredHeight: 16
                    running: page.waiting
                }

                Caption {
                    text: qsTr("Waiting for approval...")
                }
            }

            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: 28
                spacing: 8

                Button {
                    Layout.preferredWidth: 160
                    text: qsTr("Open browser again")
                    onClicked: page.cloud.reopenBrowser()
                }

                Button {
                    Layout.preferredWidth: 160
                    text: qsTr("Cancel")
                    onClicked: page.cloud.cancelSignIn()
                }
            }
        }
    }

    Caption {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 20
        visible: !page.waiting
        horizontalAlignment: Text.AlignHCenter
        textFormat: Text.RichText
        text: qsTr("By signing in, you agree to our %1 and %2.")
            .arg(`<a href="${page.cloud.termsUrl}" style="color: ${system.accent}; text-decoration: none">${qsTr("Terms of Service")}</a>`)
            .arg(`<a href="${page.cloud.privacyUrl}" style="color: ${system.accent}; text-decoration: none">${qsTr("Privacy Policy")}</a>`)
        onLinkActivated: link => page.cloud.openUrl(link)

        HoverHandler {
            cursorShape: parent.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor
        }
    }

    SystemPalette {
        id: system
    }
}
