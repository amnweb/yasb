pragma ComponentBehavior: Bound

import QtQuick
import Yasb.AppWindow

// An addon's card and its place in the grid
Item {
    id: cell

    required property var modelData
    required property int index
    required property AddonsState host
    required property bool arriving
    required property int columns
    required property real rowWidth
    property int order: index
    readonly property int column: index % columns
    property real rise
    // True for new cells until the next event loop pass
    property bool born: true

    Component.onCompleted: {
        if (arriving)
            arrive()
        Qt.callLater(cell.settle)
    }
    onArrivingChanged: if (arriving && born)
        arrive()

    // The position of a column in whole pixels. Remaining pixels are distributed over the columns.
    function edge(column: int): int {
        return Math.round(column * rowWidth / columns)
    }

    function settle() {
        born = false
    }

    function arrive() {
        opacity = 0
        rise = 16
        arrival.restart()
    }

    SequentialAnimation {
        id: arrival

        PauseAnimation {
            duration: 80 + Math.min(cell.order, 11) * 30
        }

        ParallelAnimation {
            NumberAnimation {
                target: cell
                property: "opacity"
                to: 1
                duration: 250
            }

            NumberAnimation {
                target: cell
                property: "rise"
                to: 0
                duration: 250
                easing.type: Easing.BezierSpline
                easing.bezierCurve: Colors.decelerate
            }
        }
    }

    AddonCard {
        x: cell.edge(cell.column) - cell.column * cell.width
        width: cell.edge(cell.column + 1) - cell.edge(cell.column) - cell.host.columnGap
        height: cell.host.cardHeight
        transform: Translate {
            y: cell.rise
        }
        host: cell.host
        addon: cell.modelData
        onClicked: cell.host.shown = cell.modelData
    }
}
