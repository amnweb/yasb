pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.AppWindow

Item {
    id: page

    required property Cloud cloud

    Flickable {
        id: flick

        anchors.fill: parent
        contentHeight: column.implicitHeight + 40
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: column

            x: 24
            y: 16
            width: flick.width - 48
            spacing: 4

            Label {
                Layout.bottomMargin: 8
                text: qsTr("Settings")
                font.pixelSize: 20
                font.weight: Font.DemiBold
            }

            InfoBar {
                Layout.fillWidth: true
                Layout.bottomMargin: 8
                visible: page.cloud.accountProblem !== ""
                severity: page.cloud.accountState === "critical" ? "critical" : "warning"
                title: page.cloud.accountProblem
            }

            SettingCard {
                Layout.fillWidth: true
                glyph: "\uE895"
                heading: qsTr("Automatic backup")
                description: page.cloud.canWrite ? qsTr("Back up your configuration shortly after you change it")
                    : qsTr("Needs an active subscription. Your exclude rules are kept either way.")

                Label {
                    enabled: page.cloud.canWrite
                    text: autoBackup.checked ? qsTr("On") : qsTr("Off")
                }

                Switch {
                    id: autoBackup

                    Accessible.name: qsTr("Automatic backup")
                    checked: page.cloud.autoBackup
                    enabled: page.cloud.canWrite
                    onToggled: {
                        page.cloud.setAutoBackup(checked)
                        checked = Qt.binding(() => page.cloud.autoBackup)
                    }
                }
            }

            SettingCard {
                Layout.fillWidth: true
                glyph: "\uE8B7"
                heading: qsTr("Excluded files")
                description: qsTr("Files and folders left out of every backup")
                details: [
                    Caption {
                        Layout.fillWidth: true
                        text: qsTr("Logs, caches and temporary files are already excluded. %1 is always kept.")
                            .arg(page.cloud.alwaysKept)
                    },
                    LinkButton {
                        Layout.leftMargin: -leftPadding
                        text: qsTr("Learn more")
                        onClicked: page.cloud.openDocs()
                    },
                    InfoBar {
                        Layout.fillWidth: true
                        visible: page.cloud.infoSeverity !== ""
                        title: page.cloud.infoTitle
                        message: page.cloud.infoMessage
                        severity: page.cloud.infoSeverity
                    },
                    Caption {
                        visible: page.cloud.excludeRules.length === 0
                        text: qsTr("No patterns yet")
                    },
                    Repeater {
                        model: page.cloud.excludeRules

                        Rectangle {
                            id: rule

                            required property string modelData

                            Layout.fillWidth: true
                            implicitHeight: ruleRow.implicitHeight + 12
                            radius: 4
                            color: Colors.subtleFill

                            RowLayout {
                                id: ruleRow

                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 6

                                Label {
                                    Layout.fillWidth: true
                                    text: rule.modelData
                                    elide: Text.ElideRight
                                }

                                Button {
                                    text: qsTr("Remove")
                                    onClicked: page.cloud.removeRule(rule.modelData)
                                }
                            }
                        }
                    }
                ]

                Button {
                    text: qsTr("Preview")
                    onClicked: page.cloud.previewExcluded()
                }

                Button {
                    text: qsTr("Add rule")
                    onClicked: {
                        ruleField.text = ""
                        ruleDialog.open()
                        ruleField.forceActiveFocus()
                    }
                }
            }

            SettingCard {
                Layout.fillWidth: true
                glyph: "\uEBE8"
                heading: qsTr("Detailed logging")
                description: qsTr("Record everything the app does, not only problems. Turn on before reporting a bug.")

                Label {
                    text: debugLogging.checked ? qsTr("On") : qsTr("Off")
                }

                Switch {
                    id: debugLogging

                    Accessible.name: qsTr("Detailed logging")
                    checked: page.cloud.debugLogging
                    onToggled: {
                        page.cloud.setDebugLogging(checked)
                        checked = Qt.binding(() => page.cloud.debugLogging)
                    }
                }
            }

            SettingCard {
                Layout.fillWidth: true
                glyph: "\uE8A5"
                heading: qsTr("Log file")
                description: page.cloud.logFile

                Button {
                    text: qsTr("Open")
                    onClicked: page.cloud.openLogFolder()
                }
            }
        }
    }

    Dialog {
        id: ruleDialog

        anchors.centerIn: Overlay.overlay
        width: Math.min(460, page.width - 48)
        modal: true
        title: qsTr("Add Rule")

        ColumnLayout {
            width: ruleDialog.availableWidth
            spacing: 12

            Label {
                Layout.fillWidth: true
                text: qsTr("Files matching this pattern are left out of every backup:")
                wrapMode: Text.Wrap
            }

            TextField {
                id: ruleField

                Layout.fillWidth: true
                placeholderText: qsTr("e.g., *.env  or  secrets/*")
                onAccepted: ruleDialog.accept()
            }
        }

        footer: DialogButtonBox {
            Button {
                text: qsTr("Add")
                highlighted: true
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }

            Button {
                text: qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }

        onAccepted: page.cloud.addRule(ruleField.text)
    }
}
