import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Button {
    id: link

    flat: true
    leftPadding: 8
    rightPadding: 8
    palette.buttonText: system.accent

    contentItem: RowLayout {
        spacing: 6

        Label {
            Layout.alignment: Qt.AlignVCenter
            text: link.text
            color: system.accent
        }

        Glyph {
            Layout.alignment: Qt.AlignVCenter
            text: "\uE8A7"
            font.pixelSize: 14
            color: system.accent
        }
    }

    SystemPalette {
        id: system
    }
}
