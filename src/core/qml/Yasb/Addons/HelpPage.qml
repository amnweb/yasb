pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb.AppWindow

// What the Addons window is for, and how to install, turn on and turn off an addon
Item {
    id: page

    required property AddonsState host
    // The colors of the example, as an editor shows YAML: the keys, the values, and the marks between them
    readonly property color keyColor: Colors.dark ? "#9cdcfe" : "#0451a5"
    readonly property color valueColor: Colors.dark ? "#ce9178" : "#a31515"
    readonly property color markColor: Colors.dark ? "#d4d4d4" : "#383838"

    // One numbered step: a heading and its text, with whatever else is put inside under them
    component Step: RowLayout {
        id: step

        property string number
        property string title
        property string body
        default property alias more: extra.data

        Layout.fillWidth: true
        spacing: 16

        Label {
            Layout.alignment: Qt.AlignTop
            Layout.preferredWidth: 32
            Layout.topMargin: -8
            text: step.number
            font.pixelSize: 38
            font.weight: Font.Thin
            color: Colors.tertiaryText
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            spacing: 6

            Label {
                Layout.fillWidth: true
                text: step.title
                font.pixelSize: 16
                font.weight: Font.DemiBold
            }

            Label {
                Layout.fillWidth: true
                text: step.body
                lineHeight: 1.15
                wrapMode: Text.Wrap
            }

            ColumnLayout {
                id: extra

                Layout.fillWidth: true
                // Nothing in it, nothing added to the gaps
                visible: children.length > 0
                spacing: 10
            }
        }
    }

    // A note, as an info bar is in WinUI: a small icon and the text on a surface
    component InfoBar: Rectangle {
        id: bar

        property string text

        Layout.fillWidth: true
        implicitHeight: barContent.implicitHeight + 24
        radius: 4
        color: Colors.cardFill
        border.color: Colors.cardStroke

        RowLayout {
            id: barContent

            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            spacing: 12

            Glyph {
                Layout.alignment: Qt.AlignVCenter
                text: "\uE946"
                font.pixelSize: 16
                color: Colors.secondaryText
            }

            Label {
                Layout.alignment: Qt.AlignVCenter
                Layout.fillWidth: true
                text: bar.text
                lineHeight: 1.1
                wrapMode: Text.Wrap
            }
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
            width: Math.min(flick.width - 48, 640)
            spacing: 28

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Label {
                    text: qsTr("How to")
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Get widgets, themes, layouts and full configs that other people made, then tell YASB "
                        + "to use them.")
                    color: Colors.secondaryText
                    lineHeight: 1.15
                    wrapMode: Text.Wrap
                }
            }

            Step {
                number: "1"
                title: qsTr("Install it")
                body: qsTr("Open an addon and press Install. It goes into your config folder, but your bar stays the "
                    + "same for now.")

                InfoBar {
                    text: qsTr("A config replaces your whole config, so YASB saves a backup of yours first.")
                }
            }

            Step {
                number: "2"
                title: qsTr("Turn it on")
                body: qsTr("Add the addon's id to %1. A widget goes in a bar's list of widgets, a theme or a layout "
                    + "goes on the bar itself. The addon's page shows the exact line.")
                    .arg(page.host.addons.configFile)

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: code.implicitHeight + 28
                    radius: 4
                    color: Colors.dark ? "#1c1c1c" : "#fafafa"
                    border.color: Colors.cardStroke

                    Column {
                        id: code

                        x: 16
                        y: 14

                        Repeater {
                            // A line is its parts, each a kind and its text. The lines you add are in full color, the
                            // rest are dimmed
                            model: [
                                { added: false, parts: [["key", "bars"], ["mark", ":"]] },
                                { added: false, parts: [["key", "  yasb-bar"], ["mark", ":"]] },
                                { added: true, parts: [["key", "    theme"], ["mark", ":"], ["value", " amnweb.nord"]] },
                                {
                                    added: true,
                                    parts: [["key", "    layout"], ["mark", ":"], ["value", " amnweb.rounded"]]
                                },
                                { added: false, parts: [["key", "    widgets"], ["mark", ":"]] },
                                { added: false, parts: [["key", "      right"], ["mark", ":"]] },
                                { added: true, parts: [["mark", "        -"], ["value", " amnweb.clock"]] }
                            ]

                            Row {
                                id: line

                                required property var modelData

                                opacity: modelData.added ? 1 : 0.5

                                Repeater {
                                    model: line.modelData.parts

                                    Label {
                                        required property var modelData

                                        text: modelData[1]
                                        font.family: "Consolas"
                                        font.pixelSize: 14
                                        color: modelData[0] === "key" ? page.keyColor
                                            : modelData[0] === "value" ? page.valueColor : page.markColor
                                    }
                                }
                            }
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Save the file and the bar updates on its own.")
                    lineHeight: 1.15
                    wrapMode: Text.Wrap
                }
            }

            Step {
                number: "3"
                title: qsTr("Turn it off")
                body: qsTr("Delete its line from %1 and save. The addon stays installed, so you can put the line back "
                    + "any time.").arg(page.host.addons.configFile)

                Label {
                    Layout.fillWidth: true
                    text: qsTr("To get rid of it for good, go to Installed, click More on it, choose Open folder and "
                        + "delete the folder.")
                    color: Colors.secondaryText
                    lineHeight: 1.15
                    wrapMode: Text.Wrap
                }
            }
        }
    }
}
