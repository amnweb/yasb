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
        return host.addons.addons.filter(other => other.type === addon.type && other.id !== addon.id)
            .sort(host.byInstalls).slice(0, 6)
    }
    readonly property bool wide: Window.width >= 1280
    // The content is at most 1860 wide
    readonly property int margin: Math.max(Window.width >= 1540 ? 160 : Window.width >= 908 ? 80 : 40,
        Math.floor((flick.width - 1860) / 2))
    readonly property bool viewing: viewer.visible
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
            return qsTr("Add %1 to widgets in %2").arg(addon.id).arg(host.addons.configFile)
        return qsTr("Set your bar's %1 to %2 in %3").arg(addon.type).arg(addon.id).arg(host.addons.configFile)
    }

    onAddonChanged: {
        viewer.close()
        about = ""
        changes = ""
        if (addon) {
            readmeLoading = true
            host.addons.loadReadme(addon.id)
            // Later, once the opening animation runs, so the header's colour fades in with it
            Qt.callLater(() => flick.contentY = 0)
            sliding.stop()
            strip.contentX = 0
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
        property alias tools: toolRow.data

        Layout.fillWidth: true
        implicitHeight: line.y + line.height + body.implicitHeight + 32
        radius: 8
        color: Colors.cardFill
        border.color: Colors.cardStroke

        Label {
            x: 16
            height: line.y
            verticalAlignment: Text.AlignVCenter
            text: card.heading
            font.pixelSize: 16
            font.weight: Font.DemiBold
        }

        Row {
            id: toolRow

            anchors.right: parent.right
            anchors.rightMargin: 8
            y: (line.y - height) / 2
        }

        Rectangle {
            id: line

            y: 46
            width: parent.width
            height: 1
            color: page.host.divider
        }

        ColumnLayout {
            id: body

            anchors.top: line.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: 16
        }
    }

    component TurnButton: Button {
        id: turnButton

        property bool shown

        anchors.verticalCenter: parent?.verticalCenter
        anchors.margins: 8
        width: 28
        height: 28
        padding: 0
        // Still takes clicks when faded out, so one click too many does not open the image under it
        visible: strip.last > 0
        opacity: shown ? 1 : 0
        focusPolicy: Qt.NoFocus
        background: Rectangle {
            radius: 14
            color: Colors.dark ? "#2c2c2c" : "#f9f9f9"
        }
        contentItem: Glyph {
            text: turnButton.text
            font.pixelSize: 8
            color: turnButton.hovered ? Colors.secondaryText : Colors.tertiaryText
        }

        Behavior on opacity {
            NumberAnimation {
                duration: 167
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

            x: page.margin
            y: 64
            width: flick.width - 2 * page.margin
            spacing: 12
            visible: page.ready

            RowLayout {
                id: header

                Layout.fillWidth: true
                Layout.bottomMargin: 28
                spacing: 24

                RoundedImage {
                    Layout.alignment: Qt.AlignTop
                    Layout.preferredWidth: 168
                    Layout.preferredHeight: 168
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
                        Layout.rightMargin: discover.visible && page.wide
                            ? discover.Layout.preferredWidth + columns.columnSpacing : 0
                        Layout.topMargin: 12
                        text: page.ready ? page.addon.description : ""
                        wrapMode: Text.Wrap
                    }

                    RowLayout {
                        Layout.topMargin: 16
                        spacing: 8

                        Button {
                            Layout.preferredWidth: Math.max(136, implicitWidth)
                            text: page.busy ? (page.offer === "update" ? qsTr("Updating...") : qsTr("Installing..."))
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
                            Layout.preferredWidth: Math.max(implicitWidth,
                                copiedText.advanceWidth + leftPadding + rightPadding)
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
                columnSpacing: 48
                rowSpacing: 12

                ColumnLayout {
                    Layout.fillWidth: true
                    // Keeps its width while it is still empty
                    Layout.maximumWidth: Number.POSITIVE_INFINITY
                    Layout.alignment: Qt.AlignTop
                    spacing: 12

                    Rectangle {
                        objectName: "knownProblems"
                        Layout.fillWidth: true
                        implicitHeight: problemsText.implicitHeight + 24
                        visible: page.ready && page.addon.broken
                        radius: 8
                        color: page.host.cautionBackground
                        border.color: Colors.cardStroke

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 10

                            Glyph {
                                Layout.alignment: Qt.AlignTop
                                Layout.topMargin: 2
                                text: "\uE7BA"
                                color: Colors.cautionText
                            }

                            Label {
                                id: problemsText

                                Layout.fillWidth: true
                                text: qsTr("<b>This addon has known problems.</b> Some parts may not work with the newest "
                                    + "YASB. Its author has been told.")
                                textFormat: Text.StyledText
                                wrapMode: Text.Wrap
                            }
                        }
                    }

                    Card {
                        visible: page.gallery.length > 0
                        heading: qsTr("Images")

                        tools: Button {
                            width: 32
                            height: 32
                            padding: 0
                            flat: true
                            contentItem: Glyph {
                                text: "\uE76C"
                                font.pixelSize: 14
                            }
                            onClicked: viewer.show(0)
                        }

                        Item {
                            Layout.fillWidth: true
                            // Images run to the edges of the card
                            Layout.leftMargin: -16
                            Layout.rightMargin: -16
                            implicitHeight: strip.imageSize

                            HoverHandler {
                                id: overImages
                            }

                            Flickable {
                                id: strip

                                readonly property int imageSize: 240
                                readonly property real last: Math.max(0, contentWidth - width)

                                function turn(direction: int) {
                                    const from = sliding.running ? sliding.to : contentX
                                    let to = direction > 0 ? last : 0
                                    for (let i = 0; i < pictures.count; i++) {
                                        const start = pictures.itemAt(i).x
                                        if (direction > 0 && start > from + 1)
                                            to = Math.min(to, start)
                                        else if (direction < 0 && start < from - 1)
                                            to = Math.max(to, start)
                                    }
                                    sliding.to = to
                                    sliding.restart()
                                }

                                anchors.fill: parent
                                contentWidth: thumbs.width + 32
                                flickableDirection: Flickable.HorizontalFlick
                                boundsBehavior: Flickable.StopAtBounds
                                clip: true
                                onDragStarted: sliding.stop()
                                onLastChanged: if (Math.max(contentX, sliding.to) > last) {
                                    sliding.stop()
                                    contentX = Math.min(contentX, last)
                                }

                                NumberAnimation {
                                    id: sliding

                                    target: strip
                                    property: "contentX"
                                    duration: 250
                                    easing.type: Easing.BezierSpline
                                    easing.bezierCurve: Colors.decelerate
                                }

                                Row {
                                    id: thumbs

                                    x: 16
                                    height: strip.imageSize
                                    spacing: 16

                                    Repeater {
                                        id: pictures

                                        model: page.gallery

                                        delegate: RoundedImage {
                                            id: thumb

                                            required property string modelData
                                            required property int index
                                            readonly property bool loaded: imageHeight > 0
                                            readonly property real fit: Math.min(1, strip.imageSize / imageHeight,
                                                (strip.width - 32) / imageWidth)

                                            anchors.verticalCenter: parent?.verticalCenter
                                            width: loaded ? imageWidth * fit : strip.imageSize
                                            height: loaded ? imageHeight * fit : strip.imageSize
                                            radius: 8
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

                            TurnButton {
                                anchors.left: parent.left
                                text: "\uEDD9"
                                shown: overImages.hovered && strip.contentX > 1
                                onClicked: strip.turn(-1)
                            }

                            TurnButton {
                                anchors.right: parent.right
                                text: "\uEDDA"
                                shown: overImages.hovered && strip.contentX < strip.last - 1
                                onClicked: strip.turn(1)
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
                    // Below the text it waits for it, or the text would push it down
                    visible: page.more.length > 0 && (page.wide || !page.readmeLoading)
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
                                    color: Colors.dark ? Qt.alpha("#ffffff", 0.05) : Qt.alpha("#000000", 0.03)
                                    opacity: hover.hovered ? 1 : 0

                                    Behavior on opacity {
                                        NumberAnimation {
                                            duration: 83
                                        }
                                    }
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
