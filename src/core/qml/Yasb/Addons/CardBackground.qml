import QtQuick
import QtQuick.Effects
import Yasb.AppWindow

// A card's background, with a shadow when raised
Rectangle {
    id: root

    // From 0 to 1
    required property real raised

    radius: 8
    color: Colors.cardFill
    border.color: Colors.cardStroke

    RectangularShadow {
        z: -1
        anchors.fill: parent
        radius: 8
        blur: 6
        offset: Qt.vector2d(0, 4)
        color: Qt.alpha("#000000", Colors.dark ? 0.18 : 0.14)
        opacity: root.raised
    }
}
