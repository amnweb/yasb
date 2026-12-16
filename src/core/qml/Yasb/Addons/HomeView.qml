pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb.AppWindow

// The Home page
Flickable {
    id: view

    required property AddonsState host
    required property bool arriving
    required property bool counted
    readonly property int columns: host.columns(width)
    readonly property var weekly: {
        const popular = host.addons.popular
        return host.addons.addons.filter(addon => popular[addon.id]?.week > 0)
            .sort((a, b) => popular[b.id].week - popular[a.id].week || b.released.localeCompare(a.released))
    }

    boundsBehavior: Flickable.StopAtBounds
    contentHeight: content.implicitHeight + 2 * host.rowGap
    ScrollBar.vertical: ScrollBar {}

    ColumnLayout {
        id: content

        y: view.host.rowGap
        width: view.width - view.host.columnGap
        spacing: view.host.rowGap

        PromoCard {
            Layout.fillWidth: true
            host: view.host
        }

        ColumnLayout {
            // Keeps its place until the install counts come
            visible: !view.counted || view.weekly.length > 0
            spacing: 12

            Label {
                text: qsTr("Popular this week")
                font.pixelSize: 20
                font.weight: Font.DemiBold
            }

            RowLayout {
                id: shelf

                Layout.fillWidth: true
                Layout.preferredHeight: 120
                spacing: view.host.columnGap
                uniformCellSizes: true
                opacity: view.counted ? 1 : 0

                Behavior on opacity {
                    NumberAnimation {
                        duration: 250
                    }
                }

                Repeater {
                    model: view.weekly.slice(0, 3)

                    PopularCard {
                        required property var modelData
                        required property int index

                        Layout.fillWidth: true
                        visible: index < 2 || shelf.width >= 800
                        host: view.host
                        addon: modelData
                        onClicked: view.host.shown = modelData
                    }
                }
            }
        }

        Repeater {
            model: ["widget", "theme", "config", "layout"]

            ColumnLayout {
                id: section

                required property string modelData
                required property int index
                readonly property var newest: view.host.addons.addons.filter(addon => addon.type === modelData)
                    .slice(0, 8)

                visible: newest.length > 0
                spacing: 12

                Button {
                    id: heading

                    flat: true
                    // In line with the other headings until the pointer is over it
                    leftPadding: hovered ? 12 : 0
                    rightPadding: 24 - leftPadding
                    text: view.host.plural(section.modelData)
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    onClicked: view.host.showSection(section.modelData)

                    Behavior on leftPadding {
                        NumberAnimation {
                            duration: 167
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: Colors.decelerate
                        }
                    }

                    background: Rectangle {
                        radius: 4
                        color: heading.down ? Colors.subtlePressed : heading.hovered ? Colors.subtleFill
                            : Qt.alpha(Colors.subtleFill, 0)

                        Behavior on color {
                            ColorAnimation {
                                duration: 167
                            }
                        }
                    }

                    contentItem: RowLayout {
                        spacing: 8

                        Label {
                            text: heading.text
                            font: heading.font
                        }

                        Glyph {
                            text: "\uE76C"
                            font.pixelSize: 14
                        }
                    }
                }

                Row {
                    Layout.fillWidth: true
                    Layout.preferredHeight: view.host.cardHeight

                    Repeater {
                        model: section.newest

                        AddonCell {
                            width: Math.floor(view.width / view.columns)
                            height: view.host.cardHeight
                            visible: index < view.columns
                            host: view.host
                            arriving: view.arriving
                            columns: view.columns
                            rowWidth: view.width
                            order: section.index * view.columns + index
                        }
                    }
                }
            }
        }
    }
}
