import QtQuick
import QtQuick.Effects

Rectangle {
    radius: 8
    color: Colors.dark ? "#2c2c2c" : "#f9f9f9"
    border.color: Colors.dark ? "#232323" : "#eaeaea"

    RectangularShadow {
        z: -1
        anchors.fill: parent
        radius: 8
        blur: 16
        offset.y: 8
        color: Colors.dark ? "#42000000" : "#24000000"
    }
}
