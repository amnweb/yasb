pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes
import Yasb
import Yasb.AppWindow

// Shows totals and a chart per day or week
Rectangle {
    id: chart

    required property AddonsState host
    // Objects with name and value. Entries with key, color and fill also have a line in the chart.
    required property list<var> figures
    required property var periods
    // Shows bars for the installs instead of lines
    property bool daily: false
    // Addons.Loading, Ready or Failed
    required property int progress
    readonly property bool ready: progress === Addons.Ready
    readonly property real step: plot.width / periods.length
    readonly property int hovered: ready && mouse.hovered
        ? Math.min(periods.length - 1, Math.floor(mouse.point.position.x / step)) : -1
    // The value of the middle grid line, rounded up to 1, 2 or 5 times a power of ten
    readonly property int half: {
        const needed = Math.max(1, ...periods.map(period => daily ? period.installs
            : Math.max(period.installs, period.updates))) / 2
        const power = 10 ** Math.floor(Math.log10(Math.max(1, needed)))
        return [1, 2, 5, 10].map(part => part * power).find(value => value >= needed)
    }
    readonly property int dateEvery: Math.ceil(periods.length / Math.max(1, Math.floor(plot.width / 72)))

    function middle(period: int): real {
        return (period + 0.5) * step
    }

    function level(value: int): real {
        return plot.height * (1 - value / (2 * half))
    }

    function amounts(installs: int, updates: int): string {
        return (installs === 1 ? qsTr("%1 install, ") : qsTr("%1 installs, ")).arg(host.number(installs))
            + (updates === 1 ? qsTr("%1 update") : qsTr("%1 updates")).arg(host.number(updates))
    }

    Layout.fillWidth: true
    implicitHeight: 209
    radius: 4
    color: Colors.cardFill
    // The normal border color is too dark on the blurred picture
    border.color: Colors.dark ? host.divider : Colors.cardStroke
    onHoveredChanged: if (hovered >= 0)
        tooltip.period = hovered

    Row {
        x: 20
        y: 14
        spacing: 40

        Repeater {
            model: chart.figures

            Column {
                id: figure

                required property var modelData

                spacing: 2

                Row {
                    spacing: 6

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 8
                        height: 8
                        radius: 4
                        visible: !!figure.modelData.key
                        color: figure.modelData.color ?? "transparent"
                    }

                    Label {
                        text: figure.modelData.name
                        font.pixelSize: 12
                        color: Colors.secondaryText
                    }
                }

                Label {
                    text: chart.ready ? chart.host.number(figure.modelData.value) : ""
                    font.pixelSize: 28
                    font.weight: Font.DemiBold
                }
            }
        }
    }

    Label {
        anchors.right: parent.right
        anchors.rightMargin: 20
        y: 14
        visible: !chart.daily
        text: qsTr("Per week")
        font.pixelSize: 12
        color: Colors.secondaryText
    }

    Item {
        id: plot

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 60
        anchors.rightMargin: 20
        anchors.bottomMargin: 40
        height: 84

        HoverHandler {
            id: mouse
        }

        Repeater {
            model: 3

            Rectangle {
                id: gridLine

                required property int index

                // Hidden if there is a message, because it is shown here
                visible: chart.ready || index !== 1
                y: chart.level(index * chart.half)
                width: plot.width
                height: 1
                color: chart.host.divider

                Label {
                    x: -width - 10
                    anchors.verticalCenter: parent.verticalCenter
                    visible: chart.ready
                    text: chart.host.number(gridLine.index * chart.half)
                    font.pixelSize: 11
                    color: Colors.tertiaryText
                }
            }
        }

        BusyIndicator {
            anchors.centerIn: parent
            visible: running
            running: chart.visible && chart.progress === Addons.Loading
        }

        Label {
            anchors.centerIn: parent
            visible: chart.progress === Addons.Failed
            text: qsTr("Stats not available, try again later")
            color: Colors.secondaryText
        }

        // Counted from the end, so that the last day always has a label
        Repeater {
            model: Math.ceil(chart.periods.length / chart.dateEvery)

            Label {
                required property int index
                readonly property int period: Math.max(0, chart.periods.length - 1 - index * chart.dateEvery)

                x: Math.min(plot.width - width, chart.middle(period) - width / 2)
                y: plot.height + 8
                text: chart.host.date(chart.periods[period].date, "d MMM")
                font.pixelSize: 11
                color: Colors.tertiaryText
            }
        }

        Repeater {
            model: chart.daily ? chart.periods : []

            Rectangle {
                required property var modelData
                required property int index

                x: chart.middle(index) - width / 2
                y: chart.level(modelData.installs)
                width: Math.min(24, chart.step - 2)
                height: plot.height - y
                topLeftRadius: Math.min(4, height)
                topRightRadius: topLeftRadius
                color: system.accent
                opacity: chart.hovered < 0 || chart.hovered === index ? 1 : 0.5
            }
        }

        Rectangle {
            x: chart.middle(chart.hovered)
            width: 1
            height: plot.height
            visible: !chart.daily && chart.hovered >= 0
            color: Colors.tertiaryText
        }

        Repeater {
            model: chart.ready ? chart.figures.filter(figure => figure.key) : []

            Shape {
                id: line

                required property var modelData
                readonly property list<point> points: chart.periods.map((period, index) =>
                    Qt.point(chart.middle(index), chart.level(period[modelData.key])))
                readonly property point marked: points[chart.hovered >= 0 ? chart.hovered : points.length - 1]

                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer

                ShapePath {
                    strokeWidth: -1
                    fillGradient: LinearGradient {
                        y2: plot.height

                        GradientStop {
                            position: 0
                            color: Qt.alpha(line.modelData.color, line.modelData.fill)
                        }

                        GradientStop {
                            position: 1
                            color: "transparent"
                        }
                    }

                    PathPolyline {
                        path: [Qt.point(line.points[0].x, plot.height), ...line.points,
                            Qt.point(line.points[line.points.length - 1].x, plot.height)]
                    }
                }

                ShapePath {
                    strokeColor: line.modelData.color
                    strokeWidth: 2
                    fillColor: "transparent"
                    joinStyle: ShapePath.RoundJoin

                    PathPolyline {
                        path: line.points
                    }
                }

                Rectangle {
                    x: line.marked.x - 5
                    y: line.marked.y - 5
                    width: 10
                    height: 10
                    radius: 5
                    color: line.modelData.color
                    border.width: 2
                    border.color: Colors.dark ? "#303030" : "#fdfdfd"
                }
            }
        }

        ToolTip {
            id: tooltip

            // Keep the value while the tooltip fades out
            property int period
            readonly property var counts: chart.periods[period]

            visible: chart.hovered >= 0
            x: Math.max(0, Math.min(plot.width - width, chart.middle(period) - width / 2))
            y: -height - 4
            text: (chart.daily ? "%1" : qsTr("Week to %1")).arg(chart.host.date(counts.date)) + "\n"
                + chart.amounts(counts.installs, counts.updates)
        }
    }

    SystemPalette {
        id: system
    }
}
