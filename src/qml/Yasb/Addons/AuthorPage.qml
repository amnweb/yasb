pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes
import Yasb
import Yasb.AppWindow

// The page of an author with their addons and install statistics
Item {
    id: page

    required property AddonsState host
    readonly property string author: host.author
    property var statistics: null
    property int progress: Addons.Loading
    readonly property bool ready: statistics !== null && progress === Addons.Ready
    property string avatar
    property var order: ({ key: "installs", lowestFirst: false })
    readonly property var addons: [...statistics?.addons ?? []].sort((one, other) =>
        (order.lowestFirst ? -1 : 1) * (other[order.key] - one[order.key] || other.installs - one.installs
            || other.released.localeCompare(one.released)))
    readonly property bool wide: list.width - 2 * host.detailMargin > 900
    readonly property list<var> awards: [
        { text: qsTr("Most popular"), color: "#ffc83d" },
        { text: qsTr("2nd most popular"), color: "#c3cbd3" },
        { text: qsTr("3rd most popular"), color: "#e0975c" }
    ]

    onAuthorChanged: {
        if (author === "")
            return
        statistics = null
        order = { key: "installs", lowestFirst: false }
        avatar = ""
        host.addons.loadAuthor(author)
        list.positionViewAtBeginning()
    }

    onAddonsChanged: {
        // Restore the scroll position, because setting a new model scrolls to the top
        const place = list.contentY
        list.model = addons
        list.contentY = place
    }

    Connections {
        target: page.host.addons

        function onStatisticsLoaded(author: string, state: int, statistics: var) {
            if (author !== page.author)
                return
            page.progress = state
            page.statistics = statistics
        }

        function onAvatarLoaded(author: string, avatar: string) {
            if (author === page.author)
                page.avatar = avatar
        }
    }

    SystemPalette {
        id: system
    }

    ListView {
        id: list

        anchors.fill: parent
        bottomMargin: 40
        spacing: 4
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        header: Item {
            width: list.width
            height: column.y + column.height + list.spacing
            // The charts are loaded after the list and change the height of the header
            onHeightChanged: list.positionViewAtBeginning()

            HeroImage {
                x: 1
                y: 1
                width: list.width - 2
                height: column.y + charts.y + charts.height / 2 - y
                source: page.avatar
                scrolled: list.contentY - list.originY
            }

            ColumnLayout {
                id: column

                x: page.host.detailMargin
                y: 40
                width: list.width - 2 * x
                spacing: 4

                RowLayout {
                    Layout.bottomMargin: 20
                    spacing: 16

                    RoundedImage {
                        Layout.preferredWidth: 56
                        Layout.preferredHeight: 56
                        radius: 28
                        source: page.avatar
                        fill: Colors.subtleFill
                        glyph: "\uE77B"
                        glyphSize: 24
                        glyphColor: Colors.secondaryText

                        Rectangle {
                            anchors.fill: parent
                            radius: 28
                            color: "transparent"
                            border.width: 2
                            border.color: Qt.alpha("#ffffff", 0.5)
                        }
                    }

                    ColumnLayout {
                        spacing: 0

                        Label {
                            Layout.fillWidth: true
                            text: page.author
                            font.pixelSize: 28
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }

                        IconLink {
                            Layout.leftMargin: -8
                            topPadding: 2
                            bottomPadding: 2
                            text: qsTr("Visit on GitHub")
                            onClicked: page.host.addons.open(`https://github.com/${page.author}`)
                        }
                    }
                }

                Loader {
                    id: charts

                    Layout.fillWidth: true
                    active: page.statistics !== null
                    sourceComponent: RowLayout {
                        spacing: 12
                        uniformCellSizes: true

                        InstallsChart {
                            host: page.host
                            progress: page.progress
                            periods: page.statistics.weeks
                            figures: [
                                { name: qsTr("Total installs"), value: page.statistics.installs,
                                    key: "installs", color: system.accent, fill: 0.4 },
                                { name: qsTr("Total updates"), value: page.statistics.updates,
                                    key: "updates", color: Colors.tertiaryText, fill: 0 }
                            ]
                        }

                        InstallsChart {
                            host: page.host
                            progress: page.progress
                            periods: page.statistics.days
                            daily: true
                            figures: [
                                { name: qsTr("Addon installs, last 30 days"), value: page.statistics.month },
                                { name: qsTr("Last 7 days"), value: page.statistics.week }
                            ]
                        }
                    }
                }

                RowLayout {
                    Layout.topMargin: 24
                    Layout.bottomMargin: 8
                    Layout.rightMargin: 16
                    spacing: 16

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Addons by %1").arg(page.author)
                        font.pixelSize: 20
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }

                    Repeater {
                        model: [
                            { key: "installs", name: qsTr("Total installs") },
                            { key: "updates", name: qsTr("Total updates") }
                        ]

                        Button {
                            id: heading

                            required property var modelData
                            readonly property color textColor: page.ready && (hovered || page.order.key === modelData.key)
                                ? palette.text : Colors.secondaryText

                            Layout.preferredWidth: 96
                            enabled: page.ready
                            topPadding: 0
                            bottomPadding: 0
                            leftPadding: 0
                            rightPadding: 0
                            text: modelData.name
                            onClicked: page.order = {
                                key: modelData.key,
                                lowestFirst: page.order.key === modelData.key && !page.order.lowestFirst
                            }

                            background: null
                            contentItem: RowLayout {
                                spacing: 6

                                Glyph {
                                    Layout.fillWidth: true
                                    text: "\uE8CB"
                                    font.pixelSize: 12
                                    color: heading.textColor
                                    horizontalAlignment: Text.AlignRight
                                }

                                Label {
                                    text: heading.text
                                    font.pixelSize: 12
                                    color: heading.textColor
                                }
                            }
                        }
                    }
                }
            }
        }

        delegate: Item {
            id: row

            required property var modelData
            readonly property var award: page.awards[modelData.place - 1]

            width: list.width
            height: 72

            ItemDelegate {
                id: card

                anchors.fill: parent
                anchors.leftMargin: page.host.detailMargin
                anchors.rightMargin: page.host.detailMargin
                leftPadding: 12
                rightPadding: 16
                Accessible.name: row.modelData.title
                onClicked: page.host.shown = row.modelData

                background: Rectangle {
                    radius: 4
                    color: !card.hovered ? Colors.cardFill : Colors.dark ? Qt.alpha("#ffffff", 0.0314)
                        : Qt.alpha("#f6f6f6", 0.502)
                    border.color: Colors.cardStroke
                }

                contentItem: RowLayout {
                    spacing: 16

                    RoundedImage {
                        Layout.preferredWidth: 48
                        Layout.preferredHeight: 48
                        source: row.modelData.cover
                        fill: Colors.subtleFill
                        glyph: page.host.typeGlyph(row.modelData.type)
                        glyphColor: Colors.secondaryText
                    }

                    ColumnLayout {
                        Layout.rightMargin: page.wide ? 64 : 0
                        uniformCellSizes: true
                        spacing: 6

                        RowLayout {
                            spacing: 12

                            Label {
                                Layout.fillWidth: true
                                Layout.maximumWidth: Math.ceil(implicitWidth)
                                text: row.modelData.title
                                font.pixelSize: 16
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }

                            Loader {
                                active: !!row.award
                                visible: active
                                sourceComponent: Rectangle {
                                    implicitWidth: prize.implicitWidth + 16
                                    implicitHeight: 20
                                    radius: 4
                                    color: Qt.alpha(page.awards[0].color, Colors.dark ? 0.15 : 0.25)
                                    border.color: Qt.alpha(page.awards[0].color, Colors.dark ? 0.4 : 0.8)

                                    RowLayout {
                                        id: prize

                                        anchors.centerIn: parent
                                        spacing: 6

                                        // Crown
                                        Shape {
                                            implicitWidth: 18
                                            implicitHeight: 15
                                            preferredRendererType: Shape.CurveRenderer

                                            ShapePath {
                                                strokeWidth: -1
                                                fillColor: Colors.dark ? row.award.color : Qt.darker(row.award.color, 1.2)

                                                PathSvg {
                                                    path: "M1.5 4.5 L5.5 8 L9 2.5 L12.5 8 L16.5 4.5 L15 14 L3 14 Z"
                                                        + " M0.1 3.8 a1.4 1.4 0 1 0 2.8 0 a1.4 1.4 0 1 0 -2.8 0"
                                                        + " M7.4 1.8 a1.6 1.6 0 1 0 3.2 0 a1.6 1.6 0 1 0 -3.2 0"
                                                        + " M15.1 3.8 a1.4 1.4 0 1 0 2.8 0 a1.4 1.4 0 1 0 -2.8 0"
                                                }
                                            }
                                        }

                                        Label {
                                            text: row.award.text
                                            font.pixelSize: 12
                                        }
                                    }
                                }
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignTop
                            text: row.modelData.description
                            font.pixelSize: 12
                            color: Colors.secondaryText
                            elide: Text.ElideRight
                        }
                    }

                    Shape {
                        id: trend

                        readonly property color color: row.modelData.falling ? Colors.criticalText : system.accent
                        readonly property list<int> counts: row.modelData.trend.map(day => day.installs + day.updates)
                        readonly property int most: Math.max(1, ...counts)
                        readonly property real step: 120 / 13
                        readonly property list<point> points: counts.map((count, day) =>
                            Qt.point(day * step, 24 * (1 - count / most)))
                        readonly property int hovered: page.ready && pointer.hovered
                            ? Math.max(0, Math.min(13, Math.round(pointer.point.position.x / step))) : -1
                        // Keep the value while the tooltip fades out
                        property int day

                        Layout.preferredWidth: 120
                        Layout.preferredHeight: 24
                        visible: page.wide
                        opacity: page.ready ? 1 : 0
                        preferredRendererType: Shape.CurveRenderer
                        onHoveredChanged: if (hovered >= 0)
                            day = hovered
                        // Manual, so there is no delay and no timeout
                        ToolTip.policy: ToolTip.Manual
                        ToolTip.visible: hovered >= 0
                        ToolTip.text: page.host.date(row.modelData.trend[day].date) + "\n"
                            + (counts[day] === 1 ? qsTr("%1 download") : qsTr("%1 downloads"))
                                .arg(page.host.number(counts[day]))

                        HoverHandler {
                            id: pointer

                            margin: trend.step / 2
                        }

                        ShapePath {
                            strokeWidth: -1
                            fillGradient: LinearGradient {
                                y2: 24

                                GradientStop {
                                    position: 0
                                    color: Qt.alpha(trend.color, 0.4)
                                }

                                GradientStop {
                                    position: 1
                                    color: "transparent"
                                }
                            }

                            PathPolyline {
                                path: [Qt.point(0, 24), ...trend.points, Qt.point(120, 24)]
                            }
                        }

                        ShapePath {
                            strokeColor: trend.color
                            strokeWidth: 2
                            fillColor: "transparent"

                            PathPolyline {
                                path: trend.points
                            }
                        }

                        Rectangle {
                            x: trend.points[trend.day].x - 5
                            y: trend.points[trend.day].y - 5
                            width: 10
                            height: 10
                            radius: 5
                            visible: trend.hovered >= 0
                            color: trend.color
                            border.width: 2
                            border.color: Colors.dark ? "#303030" : "#fdfdfd"
                        }
                    }

                    Repeater {
                        model: [row.modelData.installs, row.modelData.updates]

                        Label {
                            required property int modelData

                            Layout.preferredWidth: 96
                            text: page.ready ? page.host.number(modelData) : ""
                            horizontalAlignment: Text.AlignRight
                        }
                    }
                }
            }
        }
    }
}
