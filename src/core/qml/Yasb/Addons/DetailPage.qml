pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb.AppWindow
import Yasb.Common

// One addon and its README
Item {
    id: page

    required property AddonsState host
    required property var addon

    readonly property bool ready: !!addon
    readonly property bool busy: ready && host.addons.busy.includes(addon.id)
    // install, update or installed
    readonly property string offer: ready ? host.action(addon) : "install"
    readonly property var more: {
        if (!ready)
            return []
        const popular = host.addons.popular
        return host.addons.addons.filter(other => other.type === addon.type && other.id !== addon.id)
            .sort((a, b) => (popular[b.id] ?? 0) - (popular[a.id] ?? 0) || b.released.localeCompare(a.released))
            .slice(0, 6)
    }
    readonly property bool wide: flick.width >= 1000
    readonly property list<string> gallery: ready ? (addon.cover ? [addon.cover] : []).concat(addon.previews) : []
    property string about
    property string changes
    property bool readmeLoading: false
    readonly property real scrolled: flick.contentY
    readonly property real headerBottom: layout.y + header.y + header.height

    readonly property string usage: {
        if (!ready)
            return ""
        if (addon.type === "widget")
            return qsTr("Add %1 to a bar's widgets in %2").arg(addon.id).arg(host.addons.configFile)
        return qsTr("Set a bar's %1 to %2 in %3").arg(addon.type).arg(addon.id).arg(host.addons.configFile)
    }

    onAddonChanged: {
        about = ""
        changes = ""
        if (addon) {
            readmeLoading = true
            host.addons.loadReadme(addon.id)
            flick.contentY = 0
        }
    }

    Connections {
        target: page.host.addons

        function onReadmeLoaded(id: string, about: string, changes: string) {
            if (!page.ready || id !== page.addon.id)
                return
            page.about = about
            page.changes = changes
            page.readmeLoading = false
        }
    }

    component Card: Rectangle {
        id: card

        required property string heading
        default property alias content: body.data

        Layout.fillWidth: true
        implicitHeight: body.implicitHeight + 32
        radius: 8
        color: Colors.cardFill
        border.color: Colors.cardStroke

        ColumnLayout {
            id: body

            anchors.fill: parent
            anchors.margins: 16
            spacing: 8

            Label {
                text: card.heading
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.bottomMargin: 4
                implicitHeight: 1
                color: page.host.divider
            }
        }
    }

    ImageViewer {
        id: viewer

        images: page.gallery
    }

    Flickable {
        id: flick

        anchors.fill: parent
        contentHeight: layout.implicitHeight + 88
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: layout

            x: 40
            y: 64
            width: flick.width - 80
            spacing: 12
            visible: page.ready

            RowLayout {
                id: header

                Layout.fillWidth: true
                Layout.bottomMargin: 28
                spacing: 24

                RoundedImage {
                    Layout.alignment: Qt.AlignTop
                    Layout.preferredWidth: info.implicitHeight
                    Layout.preferredHeight: info.implicitHeight
                    radius: 8
                    source: page.ready ? page.addon.cover : ""
                    fill: Colors.subtleFill
                    glyph: "\uE91B"
                    glyphSize: 40
                    glyphColor: Colors.secondaryText
                }

                ColumnLayout {
                    id: info

                    Layout.alignment: Qt.AlignTop
                    Layout.fillWidth: true
                    spacing: 0

                    Label {
                        Layout.fillWidth: true
                        text: page.ready ? page.addon.title : ""
                        font.pixelSize: 28
                        font.weight: Font.DemiBold
                        lineHeight: 36
                        lineHeightMode: Text.FixedHeight
                        wrapMode: Text.Wrap
                    }

                    LinkButton {
                        Layout.leftMargin: -8
                        text: page.ready ? page.addon.author : ""
                        onClicked: page.host.addons.open(page.addon.authorUrl)
                    }

                    Label {
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        text: page.ready ? [
                            page.host.typeName(page.addon.type),
                            qsTr("Released %1").arg(page.host.date(page.addon.released))
                        ].join("  ·  ") : ""
                        font.pixelSize: 12
                        color: Colors.secondaryText
                        wrapMode: Text.Wrap
                    }

                    Label {
                        Layout.fillWidth: true
                        Layout.rightMargin: discover.visible && page.wide ? discover.width + columns.columnSpacing : 0
                        Layout.topMargin: 12
                        text: page.ready ? page.addon.description : ""
                        wrapMode: Text.Wrap
                    }

                    RowLayout {
                        Layout.topMargin: 16
                        spacing: 8

                        Button {
                            Layout.preferredWidth: Math.max(136, implicitWidth)
                            text: page.busy ? qsTr("Working...")
                                : page.offer === "installed" ? qsTr("Installed")
                                : page.offer === "update" ? qsTr("Update")
                                : qsTr("Install")
                            highlighted: page.offer !== "installed"
                            enabled: page.ready && !page.busy && page.offer !== "installed"
                                && page.host.canStart(page.addon.type)
                            onClicked: page.host.actRequested(page.addon)
                        }

                        Button {
                            id: copyButton

                            visible: page.ready && page.addon.type !== "config"
                            text: copied.running ? qsTr("Copied") : qsTr("Copy id")
                            Layout.preferredWidth: Math.max(implicitWidth, copiedText.advanceWidth + leftPadding + rightPadding)
                            ToolTip.visible: hovered
                            ToolTip.delay: 500
                            ToolTip.text: page.usage
                            onClicked: {
                                page.host.addons.copy(page.addon.id)
                                copied.restart()
                            }

                            TextMetrics {
                                id: copiedText

                                font: copyButton.font
                                text: qsTr("Copied")
                            }

                            Timer {
                                id: copied

                                interval: 2000
                            }
                        }

                        LinkButton {
                            text: qsTr("View on GitHub")
                            onClicked: page.host.addons.open(page.addon.pageUrl)
                        }
                    }
                }
            }

            GridLayout {
                id: columns

                Layout.fillWidth: true
                columns: page.wide ? 2 : 1
                columnSpacing: 24
                rowSpacing: 12

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    spacing: 12

                    Card {
                        visible: page.gallery.length > 0
                        heading: qsTr("Images")

                        Flow {
                            Layout.fillWidth: true
                            spacing: 8

                            Repeater {
                                model: page.gallery

                                delegate: RoundedImage {
                                    id: thumb

                                    required property string modelData
                                    required property int index

                                    width: 106
                                    height: 106
                                    source: modelData
                                    fill: Colors.subtleFill

                                    TapHandler {
                                        onTapped: viewer.show(thumb.index)
                                    }

                                    HoverHandler {
                                        cursorShape: Qt.PointingHandCursor
                                    }
                                }
                            }
                        }
                    }

                    BusyIndicator {
                        Layout.alignment: Qt.AlignHCenter
                        visible: running
                        running: page.readmeLoading
                    }

                    Card {
                        visible: page.about !== ""
                        heading: qsTr("About")

                        MarkdownView {
                            Layout.fillWidth: true
                            markdown: page.about
                        }
                    }

                    Card {
                        visible: page.changes !== ""
                        heading: qsTr("What's new in this version")

                        Label {
                            Layout.fillWidth: true
                            text: page.changes
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                        }
                    }
                }

                ColumnLayout {
                    id: discover

                    Layout.fillWidth: !page.wide
                    Layout.preferredWidth: page.wide ? 300 : -1
                    Layout.alignment: Qt.AlignTop
                    visible: page.more.length > 0
                    spacing: 0

                    Label {
                        Layout.bottomMargin: 8
                        text: qsTr("Discover more")
                        font.pixelSize: 20
                        font.weight: Font.DemiBold
                    }

                    GridLayout {
                        id: moreGrid

                        Layout.fillWidth: true
                        columns: page.wide ? 1 : 2
                        columnSpacing: 24
                        rowSpacing: 16

                        Repeater {
                            model: page.more

                            delegate: Item {
                                id: other

                                required property var modelData
                                required property int index

                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                implicitHeight: row.implicitHeight + 24

                                Rectangle {
                                    visible: other.index >= moreGrid.columns
                                    x: row.x
                                    y: -moreGrid.rowSpacing / 2
                                    width: row.width
                                    height: 1
                                    color: page.host.divider
                                }

                                Rectangle {
                                    anchors.fill: parent
                                    radius: 8
                                    color: hover.hovered ? page.host.cardHover : "transparent"
                                }

                                RowLayout {
                                    id: row

                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: 12
                                    spacing: 12

                                    RoundedImage {
                                        Layout.alignment: Qt.AlignTop
                                        Layout.preferredWidth: 72
                                        Layout.preferredHeight: 72
                                        radius: 8
                                        source: other.modelData.cover
                                        fill: Colors.subtleFill
                                        glyph: "\uE91B"
                                        glyphSize: 28
                                        glyphColor: Colors.secondaryText
                                    }

                                    ColumnLayout {
                                        Layout.alignment: Qt.AlignTop
                                        Layout.fillWidth: true
                                        spacing: 2

                                        Label {
                                            Layout.fillWidth: true
                                            text: other.modelData.title
                                            font.pixelSize: 16
                                            font.weight: Font.DemiBold
                                            wrapMode: Text.Wrap
                                            maximumLineCount: 2
                                            elide: Text.ElideRight
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            text: other.modelData.author
                                            font.pixelSize: 12
                                            color: Colors.secondaryText
                                            elide: Text.ElideRight
                                        }
                                    }
                                }

                                HoverHandler {
                                    id: hover

                                    cursorShape: Qt.PointingHandCursor
                                }

                                TapHandler {
                                    onTapped: page.host.shown = other.modelData
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
