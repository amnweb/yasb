pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Shapes

Rectangle {
    id: card

    required property AddonsState host
    // The greys of the arrows, the outermost first
    readonly property list<color> tones: ['#121212', '#181818', '#242424']
    // How far in the tip of the innermost arrow reaches, leaving the text clear
    readonly property real reach: Math.min(250, (width - 360) / 2 - 54)
    // The distance between the arrows, smaller on a narrow banner
    readonly property real step: Math.min(80, (reach - 10) / 2)

    implicitHeight: 220
    radius: 8
    color: '#080808'

    // One arrow: its tip at apex, pointing right for 1 and left for -1, its arms running past the edges
    component Arrow: Shape {
        id: arrow

        property real apex
        property int direction: 1
        property color tone

        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeWidth: 44
            strokeColor: arrow.tone
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            startX: arrow.apex - arrow.direction * 90
            startY: card.height / 2 - 130

            PathLine {
                x: arrow.apex
                y: card.height / 2
            }

            PathLine {
                x: arrow.apex - arrow.direction * 90
                y: card.height / 2 + 130
            }
        }
    }

    // Kept inside the rounded corners
    Item {
        anchors.fill: parent
        layer.enabled: true
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: mask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1
        }

        Arrow {
            apex: card.reach - 2 * card.step
            tone: card.tones[0]
        }

        Arrow {
            apex: card.reach - card.step
            tone: card.tones[1]
        }

        Arrow {
            apex: card.reach
            tone: card.tones[2]
        }

        Arrow {
            apex: card.width - (card.reach - 2 * card.step)
            direction: -1
            tone: card.tones[0]
        }

        Arrow {
            apex: card.width - (card.reach - card.step)
            direction: -1
            tone: card.tones[1]
        }

        Arrow {
            apex: card.width - card.reach
            direction: -1
            tone: card.tones[2]
        }
    }

    Rectangle {
        id: mask

        anchors.fill: parent
        radius: card.radius
        visible: false
        layer.enabled: true
    }

    ColumnLayout {
        anchors.centerIn: parent
        width: 420
        spacing: 6

        Row {
            Layout.alignment: Qt.AlignHCenter
            spacing: 8

            Label {
                text: qsTr("YASB")
                font.pixelSize: 40
                font.weight: Font.Bold
                color: "#ffffff"
            }

            Label {
                text: qsTr("Reborn")
                font.pixelSize: 40
                font.weight: Font.Thin
                color: "#ffffff"
            }
        }

        Label {
            Layout.fillWidth: true
            text: qsTr("Write widgets, themes and layouts of your own, install what others made, and share yours with "
                + "everyone.")
            color: Qt.alpha("#ffffff", 0.72)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
        }

        Button {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 14
            text: qsTr("Learn more")
            highlighted: true
            onClicked: card.host.addons.open(`${card.host.addons.docsUrl}/addons`)
        }
    }
}
