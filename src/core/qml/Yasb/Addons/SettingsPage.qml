pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb.AppWindow

Item {
    id: page

    required property AddonsState host

    component SettingRow: Rectangle {
        id: row

        property string glyph
        property string title
        property string body
        property bool checked
        signal toggled(bool checked)

        Layout.fillWidth: true
        implicitHeight: rowContent.implicitHeight + 32
        radius: 4
        color: Colors.cardFill
        border.color: Colors.cardStroke

        RowLayout {
            id: rowContent

            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            spacing: 16

            Glyph {
                Layout.alignment: Qt.AlignVCenter
                text: row.glyph
                font.pixelSize: 20
            }

            ColumnLayout {
                Layout.alignment: Qt.AlignVCenter
                Layout.fillWidth: true
                spacing: 2

                Label {
                    Layout.fillWidth: true
                    text: row.title
                    wrapMode: Text.Wrap
                }

                Label {
                    Layout.fillWidth: true
                    text: row.body
                    font.pixelSize: 12
                    color: Colors.secondaryText
                    wrapMode: Text.Wrap
                }
            }

            Label {
                Layout.alignment: Qt.AlignVCenter
                text: toggle.checked ? qsTr("On") : qsTr("Off")
            }

            Switch {
                id: toggle

                Layout.alignment: Qt.AlignVCenter
                Accessible.name: row.title
                checked: row.checked
                onToggled: {
                    row.toggled(checked)
                    checked = Qt.binding(() => row.checked)
                }
            }
        }
    }

    component Clause: ColumnLayout {
        id: clause

        property string title
        property string body

        Layout.fillWidth: true
        spacing: 4

        Label {
            Layout.fillWidth: true
            text: clause.title
            font.weight: Font.DemiBold
        }

        Label {
            Layout.fillWidth: true
            text: clause.body
            color: Colors.secondaryText
            lineHeight: 1.15
            wrapMode: Text.Wrap
        }
    }

    Flickable {
        id: flick

        anchors.fill: parent
        contentHeight: column.implicitHeight + 72
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: column

            x: 24
            y: 32
            width: Math.min(flick.width - 48, 720)
            spacing: 4

            Label {
                Layout.bottomMargin: 16
                text: qsTr("Settings")
                font.pixelSize: 20
                font.weight: Font.DemiBold
            }

            SettingRow {
                glyph: "\uE9D9"
                title: qsTr("Install statistics")
                body: qsTr("Send anonymous data when you install or update an addon. This helps us understand which "
                    + "addons people use.")
                checked: page.host.addons.countInstalls
                onToggled: checked => page.host.addons.setCountInstalls(checked)
            }

            SettingRow {
                glyph: "\uE895"
                title: qsTr("Check for updates automatically")
                body: qsTr("Get a notification when updates are available for your installed addons. Nothing is "
                    + "installed without your approval.")
                checked: page.host.addons.checkUpdates
                onToggled: checked => page.host.addons.setCheckUpdates(checked)
            }

            Label {
                Layout.topMargin: 32
                text: qsTr("Privacy")
                font.pixelSize: 16
                font.weight: Font.DemiBold
            }

            Label {
                Layout.fillWidth: true
                Layout.topMargin: 4
                Layout.bottomMargin: 12
                text: qsTr("Install statistics are anonymous. This is exactly what is collected and how it is used.")
                color: Colors.secondaryText
                wrapMode: Text.Wrap
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 16

                Clause {
                    title: qsTr("What we collect")
                    body: qsTr("When you install or update an addon from %1, YASB sends the addon ID, the version, "
                        + "and whether it was an install or an update.").arg(page.host.addons.repository)
                }

                Clause {
                    title: qsTr("What we don't collect")
                    body: qsTr("We don't collect your name, account details, device identifiers, or any information "
                        + "about your system, configuration or other addons. Your IP address is used only to filter "
                        + "out duplicate counts and is not saved with the statistics.")
                }

                Clause {
                    title: qsTr("How we use it")
                    body: qsTr("We use the totals to see which addons are popular and to decide which ones to "
                        + "feature. Totals may be shown publicly, for example on yasb.dev. We never sell this data "
                        + "or share it with third parties.")
                }

                Clause {
                    title: qsTr("Your choices")
                    body: qsTr("You can turn off install statistics at any time. When it's off, nothing is sent from "
                        + "YASB Addons or the yasbc command line. Addons installed from a GitHub link are never "
                        + "included. Automatic update checks only read addon information from GitHub and don't "
                        + "send anything about you.")
                }

                LinkButton {
                    // Line up with the text above
                    Layout.leftMargin: -leftPadding
                    text: qsTr("Privacy policy")
                    onClicked: page.host.addons.open(page.host.addons.privacyUrl)
                }
            }
        }
    }
}
