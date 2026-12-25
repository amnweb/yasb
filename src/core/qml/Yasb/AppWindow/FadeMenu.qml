import QtQuick
import QtQuick.Controls

Menu {
    topInset: 0
    bottomInset: 0
    leftInset: 0
    rightInset: 0
    background: MenuBackground {
        implicitWidth: 200
    }
    enter: Transition {
        NumberAnimation {
            property: "opacity"
            from: 0
            to: 1
            duration: 150
            easing.type: Easing.OutCubic
        }
    }
}
