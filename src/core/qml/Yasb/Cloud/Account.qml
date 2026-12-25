pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts
import Yasb
import Yasb.AppWindow

AbstractButton {
    id: account

    required property Cloud cloud

    readonly property color planColor: cloud.accountState === "critical" ? Colors.criticalText
        : cloud.accountState === "caution" ? Colors.cautionText : Colors.secondaryText

    Accessible.name: cloud.accountEmail
    ToolTip.visible: hovered && !panel.visible
    ToolTip.delay: 500
    ToolTip.text: cloud.accountEmail
    onClicked: panel.visible ? panel.close() : panel.open()

    User {
        id: user
    }

    component Avatar: Item {
        id: avatar

        property real size: 30

        implicitWidth: size
        implicitHeight: size

        Item {
            anchors.fill: parent
            layer.enabled: true
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: mask
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1
            }

            Image {
                anchors.fill: parent
                source: user.picture
                sourceSize: Qt.size(avatar.size * 2, avatar.size * 2)
                fillMode: Image.PreserveAspectCrop
                mipmap: true
            }
        }

        Rectangle {
            id: mask

            anchors.fill: parent
            radius: avatar.size / 2
            visible: false
            layer.enabled: true
        }
    }

    contentItem: Avatar {}

    Popup {
        id: panel

        x: account.width - width
        width: 320
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        onAboutToShow: y = account.height + account.mapToItem(null, 0, 0).y
        background: MenuBackground {}

        contentItem: ColumnLayout {
            spacing: 16

            RowLayout {
                spacing: 12

                Avatar {
                    size: 48
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.bottomMargin: 3
                    spacing: 0

                    Label {
                        Layout.fillWidth: true
                        text: account.cloud.accountEmail
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                        font.pixelSize: 14
                    }

                    Label {
                        Layout.fillWidth: true
                        text: account.cloud.accountPlan
                        font.pixelSize: 12
                        color: account.planColor
                        wrapMode: Text.Wrap
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                visible: account.cloud.storageUsed >= 0
                spacing: 6

                ProgressBar {
                    Layout.fillWidth: true
                    value: Math.max(0, account.cloud.storageUsed)
                }

                Label {
                    text: account.cloud.usageText
                    font.pixelSize: 12
                    color: Colors.secondaryText
                }
            }

            RowLayout {
                spacing: 8

                Button {
                    Layout.fillWidth: true
                    text: qsTr("Manage account")
                    onClicked: {
                        panel.close()
                        account.cloud.manageAccount()
                    }
                }

                Button {
                    Layout.fillWidth: true
                    text: qsTr("Sign out")
                    onClicked: {
                        panel.close()
                        account.cloud.signOut()
                    }
                }
            }
        }
    }
}
