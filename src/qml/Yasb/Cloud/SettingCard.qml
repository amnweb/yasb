import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb.AppWindow

Rectangle {
    id: card

    required property string heading
    property string description
    property string glyph
    default property alias actions: row.data
    property alias details: detailsColumn.data

    implicitHeight: column.implicitHeight + 32
    radius: 4
    color: Colors.cardFill
    border.color: Colors.cardStroke

    ColumnLayout {
        id: column

        anchors.fill: parent
        anchors.margins: 16
        spacing: 12

        RowLayout {
            id: row

            Layout.fillWidth: true
            spacing: 20

            Label {
                Layout.alignment: Qt.AlignVCenter
                Layout.leftMargin: 2
                text: card.glyph
                font.family: "Segoe Fluent Icons"
                font.pixelSize: 20
                renderType: Text.CurveRendering
            }

            ColumnLayout {
                Layout.alignment: Qt.AlignVCenter
                Layout.fillWidth: true
                spacing: 0

                Label {
                    Layout.fillWidth: true
                    text: card.heading
                    wrapMode: Text.Wrap
                }

                Caption {
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: card.description
                }
            }
        }

        ColumnLayout {
            id: detailsColumn

            Layout.fillWidth: true
            Layout.leftMargin: 42
            visible: children.length > 0
            spacing: 10
        }
    }
}
