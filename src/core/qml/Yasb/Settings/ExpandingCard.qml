import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb.AppWindow
import Yasb.Cloud

Item {
    id: card

    required property string heading
    property string description
    property string glyph
    property bool expanded: false
    default property alias options: column.data

    implicitHeight: header.height + body.height

    ItemDelegate {
        id: header

        width: card.width
        topPadding: 16
        bottomPadding: 16
        leftPadding: 18
        rightPadding: 16
        topInset: 0
        bottomInset: 0
        leftInset: 0
        rightInset: 0
        text: card.heading
        onClicked: card.expanded = !card.expanded

        background: Rectangle {
            topLeftRadius: 4
            topRightRadius: 4
            bottomLeftRadius: body.visible ? 0 : 4
            bottomRightRadius: bottomLeftRadius
            color: header.down ? (Colors.dark ? "#08ffffff" : "#4df9f9f9")
                : header.hovered ? (Colors.dark ? "#15ffffff" : "#80f9f9f9") : Colors.cardFill
            border.color: Colors.cardStroke

            Behavior on color {
                ColorAnimation {
                    duration: 167
                }
            }
        }

        contentItem: RowLayout {
            spacing: 20

            Label {
                text: card.glyph
                font.family: "Segoe Fluent Icons"
                font.pixelSize: 20
                renderType: Text.CurveRendering
                Accessible.ignored: true
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                Label {
                    Layout.fillWidth: true
                    text: card.heading
                    color: header.down ? Colors.secondaryText : palette.windowText
                }

                Caption {
                    Layout.fillWidth: true
                    text: card.description
                }
            }

            Label {
                Layout.rightMargin: 12
                text: card.expanded ? "\uE70E" : "\uE70D"
                font.family: "Segoe Fluent Icons"
                font.pixelSize: 12
                renderType: Text.CurveRendering
                Accessible.ignored: true
            }
        }
    }

    Rectangle {
        id: body

        y: header.height
        width: card.width
        height: card.expanded ? column.implicitHeight : 0
        bottomLeftRadius: 4
        bottomRightRadius: 4
        color: Colors.cardFill
        border.color: Colors.cardStroke
        // Keeps Tab out of closed options
        visible: height > 0
        clip: true

        Behavior on height {
            NumberAnimation {
                duration: card.expanded ? 333 : 167
                easing.type: Easing.BezierSpline
                easing.bezierCurve: card.expanded ? Colors.decelerate : [1, 1, 0, 1, 1, 1]
            }
        }

        ColumnLayout {
            id: column

            width: parent.width
            spacing: 0
        }
    }
}
