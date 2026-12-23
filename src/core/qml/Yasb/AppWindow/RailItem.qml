import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// An item of the rail: an icon, a label and a badge
AbstractButton {
    id: item

    required property string glyph
    property bool chosen
    property bool selectionDown: true
    property int badge

    Layout.fillWidth: true
    implicitHeight: 56
    hoverEnabled: true

    SystemPalette {
        id: system
    }

    background: Rectangle {
        radius: 6
        color: item.pressed ? Colors.subtlePressed : item.chosen || item.hovered ? Colors.subtleFill
            : Qt.alpha(Colors.subtleFill, 0)

        Behavior on color {
            ColorAnimation {
                duration: 83
            }
        }

        // Grows from the side the selection comes from, and shrinks toward the side it goes to
        Rectangle {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            width: 3
            height: 16
            radius: 1.5
            color: system.accent
            transform: Scale {
                origin.y: item.chosen === item.selectionDown ? 0 : 16
                yScale: item.chosen ? 1 : 0

                Behavior on yScale {
                    SequentialAnimation {
                        PauseAnimation {
                            duration: item.chosen ? 100 : 0
                        }

                        NumberAnimation {
                            duration: 167
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: Colors.decelerate
                        }
                    }
                }
            }
        }
    }

    contentItem: Item {
        // The chosen section shows its icon larger and no name
        Column {
            anchors.centerIn: parent

            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                text: item.glyph
                font.family: "Segoe Fluent Icons"
                font.pixelSize: 20
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                // Full only for the chosen section and under the pointer, so the rest stay quiet
                color: item.chosen ? system.accent : item.hovered ? palette.windowText : Colors.secondaryText
                scale: item.pressed ? 0.86 : 1

                Behavior on color {
                    ColorAnimation {
                        duration: 83
                    }
                }

                Behavior on scale {
                    NumberAnimation {
                        duration: 120
                        easing.type: Easing.BezierSpline
                        easing.bezierCurve: Colors.decelerate
                    }
                }

                // A dot on the icon's corner when there is something new, in place of a count
                Rectangle {
                    anchors.right: parent.right
                    anchors.rightMargin: -5
                    anchors.top: parent.top
                    anchors.topMargin: -2
                    width: 8
                    height: 8
                    radius: 4
                    visible: item.badge > 0
                    color: system.accent
                }
            }

            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                // Folds away for the chosen section, so its icon moves into the middle
                height: item.chosen ? 0 : implicitHeight
                topPadding: 4
                opacity: item.chosen ? 0 : 1
                text: item.text
                font.pixelSize: 10
                font.weight: Font.DemiBold
                color: item.pressed ? Colors.tertiaryText : item.hovered ? palette.windowText
                    : Colors.tertiaryText

                Behavior on height {
                    NumberAnimation {
                        duration: 167
                        easing.type: Easing.BezierSpline
                        easing.bezierCurve: Colors.decelerate
                    }
                }

                Behavior on opacity {
                    NumberAnimation {
                        duration: 83
                    }
                }

                Behavior on color {
                    ColorAnimation {
                        duration: 83
                    }
                }
            }
        }
    }
}
