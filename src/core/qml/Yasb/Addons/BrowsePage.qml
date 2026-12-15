pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb.AppWindow

// The addons of the chosen type, or what the search finds
Item {
    id: page

    required property AddonsState host
    // Cards come in one after another while this is set
    property bool arriving

    readonly property var shown: {
        const words = host.query.trim().toLowerCase()
        const found = host.addons.addons.filter(addon => words !== ""
            ? [addon.title, addon.id, addon.description, addon.author, addon.type]
                .some(field => field.toLowerCase().includes(words))
            : addon.type === host.section)
        if (sort.currentIndex === 0)
            return found
        return found.sort(sort.currentIndex === 1 ? host.byInstalls : (a, b) => a.title.localeCompare(b.title))
    }

    readonly property bool home: host.section === "all" && !host.searching
    // Whether the install counts have come, or failed to
    property bool counted: false

    clip: true

    Connections {
        target: page.host.addons

        function onPopularChanged() {
            page.counted = true
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: page.host.pageMargin
        anchors.rightMargin: page.host.pageMargin - page.host.columnGap
        anchors.topMargin: page.home ? 0 : 32
        spacing: 12

        RowLayout {
            Layout.fillHeight: false
            Layout.rightMargin: page.host.columnGap
            visible: !page.home
            spacing: 8

            Label {
                Layout.alignment: Qt.AlignVCenter
                Layout.fillWidth: true
                text: page.host.searching ? qsTr("Results for “%1”").arg(page.host.query.trim())
                    : page.host.plural(page.host.section)
                font.pixelSize: 20
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }

            ComboBox {
                id: sort

                Layout.alignment: Qt.AlignVCenter
                model: [qsTr("Newest"), qsTr("Popular"), qsTr("Name")]
            }
        }

        Label {
            Layout.fillWidth: true
            Layout.rightMargin: page.host.columnGap
            Layout.topMargin: -6
            visible: page.host.section === "config" && !page.host.searching
            text: qsTr("Installing a config replaces your current one. A backup is saved first.")
            color: Colors.secondaryText
            wrapMode: Text.Wrap
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !list.visible && !homeView.active

            BusyIndicator {
                anchors.centerIn: parent
                visible: running
                running: page.host.addons.state === "loading"
            }

            ColumnLayout {
                anchors.centerIn: parent
                width: Math.min(420, parent.width)
                visible: page.host.addons.state === "failed"
                spacing: 12

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Couldn't load the addons")
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                }

                Label {
                    Layout.fillWidth: true
                    text: page.host.addons.error
                    color: Colors.secondaryText
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                }

                Button {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("Try again")
                    onClicked: page.host.addons.refresh()
                }
            }

            Label {
                anchors.centerIn: parent
                visible: page.host.addons.state === "ready" && page.shown.length === 0
                text: page.host.searching ? qsTr("Nothing found.") : qsTr("Nothing here yet.")
                color: Colors.secondaryText
            }
        }

        // Room for a raised card at the top and its shadow on the left
        Item {
            id: list

            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: -page.host.columnGap
            Layout.topMargin: -2
            visible: page.host.addons.state === "ready" && page.shown.length > 0
            clip: true

            GridView {
                id: grid

                readonly property int columns: page.host.columns(width)

                anchors.fill: parent
                anchors.leftMargin: page.host.columnGap
                anchors.topMargin: 2
                boundsBehavior: Flickable.StopAtBounds
                cellWidth: Math.floor(width / columns)
                cellHeight: page.host.cardHeight + page.host.rowGap
                model: page.shown
                ScrollBar.vertical: ScrollBar {}

                delegate: AddonCell {
                    width: grid.cellWidth
                    height: grid.cellHeight
                    host: page.host
                    arriving: page.arriving
                    columns: grid.columns
                    rowWidth: grid.width
                }
            }
        }

        Loader {
            id: homeView

            Layout.fillWidth: true
            Layout.fillHeight: true
            active: page.home && page.host.addons.state === "ready"
            visible: active
            sourceComponent: HomeView {
                host: page.host
                arriving: page.arriving
                counted: page.counted
            }
        }
    }
}
