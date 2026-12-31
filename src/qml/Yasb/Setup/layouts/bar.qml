import QtQuick
import Yasb.Bar

// A bar along the whole screen edge. The widgets are set in config.yaml. This file controls the appearance of the bar,
// for example its color, radius, border, padding and spacing.
Bar {
    id: bar

    color: theme.bar.background
    radius: 0
    padding: 12
    spacing: 12

    // A line on the side facing away from the screen edge
    Rectangle {
        parent: bar.background
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: bar.edge === "bottom" ? parent.top : undefined
        anchors.bottom: bar.edge === "bottom" ? undefined : parent.bottom
        height: 1
        color: bar.border.color
    }
}
