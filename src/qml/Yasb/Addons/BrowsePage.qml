pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.AppWindow

// The addons of a type or the results of a search
Item {
    id: page

    required property AddonsState host
    // While this is set, the cards appear one after another
    property bool arriving

    readonly property var shown: {
        const found = host.searching ? host.find(host.query)
            : host.allAddons.filter(addon => addon.type === host.section)
        if (sort.currentIndex === 0)
            return found
        return found.sort(sort.currentIndex === 1 ? host.byInstalls : (a, b) => a.title.localeCompare(b.title))
    }

    readonly property bool home: host.section === "all" && !host.searching
    // Whether the install counts were loaded or could not be loaded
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
                popup.y: -popup.contentHeight / 4
                popup.background: MenuBackground {}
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
                running: page.host.addons.state === Addons.Loading
            }

            Label {
                anchors.centerIn: parent
                visible: page.host.addons.state === Addons.Ready && page.shown.length === 0
                text: page.host.searching ? qsTr("Nothing found.") : qsTr("Nothing here yet.")
                color: Colors.secondaryText
            }
        }

        // Leaves space at the top for raised cards and on the left for their shadow
        Item {
            id: list

            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: -page.host.columnGap
            Layout.topMargin: -2
            visible: page.host.addons.state === Addons.Ready && page.shown.length > 0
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
            active: page.home && page.host.addons.state === Addons.Ready
            visible: active
            sourceComponent: HomeView {
                host: page.host
                arriving: page.arriving
                counted: page.counted
            }
        }
    }
}
