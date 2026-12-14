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
            : host.section === "all" || addon.type === host.section)
        if (home || sort.currentIndex === 0)
            return found
        // Most installs first, then newest
        const popular = host.addons.popular
        return sort.currentIndex === 1
            ? found.sort((a, b) => (popular[b.id] ?? 0) - (popular[a.id] ?? 0) || b.released.localeCompare(a.released))
            : found.sort((a, b) => a.title.localeCompare(b.title))
    }

    readonly property bool home: host.section === "all" && !host.searching
    // The card is the grid's header, which has no height away from Home. The view keeps its place when the header
    // grows back, so start from the top to show the card in full
    onHomeChanged: Qt.callLater(grid.positionViewAtBeginning)

    readonly property string heading: {
        if (host.searching)
            return qsTr("Results for “%1”").arg(host.query.trim())
        switch (host.section) {
        case "widget": return qsTr("Widgets")
        case "theme": return qsTr("Themes")
        case "layout": return qsTr("Layouts")
        case "config": return qsTr("Configs")
        default: return ""
        }
    }

    readonly property string description: {
        if (host.searching)
            return ""
        const file = host.addons.configFile
        switch (host.section) {
        case "widget":
            return qsTr("Things to put on a bar, such as a clock or a media player. Add one to a bar's widgets in "
                + "%1.").arg(file)
        case "theme":
            return qsTr("The colors and fonts of a bar, its widgets, popups and menus. Set one as a bar's theme in "
                + "%1.").arg(file)
        case "layout":
            return qsTr("A bar's own look: its background, corners, border and spacing, and where its widgets go. "
                + "Set one as a bar's layout in %1.").arg(file)
        case "config":
            return qsTr("A whole YASB config: its bars, widgets, themes and layouts. Installing one replaces yours, "
                + "which is saved first.")
        default:
            return ""
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 24
        anchors.rightMargin: 12
        anchors.topMargin: page.home ? 0 : 32
        spacing: 12

        RowLayout {
            Layout.fillHeight: false
            Layout.rightMargin: 12
            visible: !page.home
            spacing: 8

            Label {
                Layout.alignment: Qt.AlignVCenter
                Layout.fillWidth: true
                text: page.heading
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
            Layout.rightMargin: 12
            Layout.topMargin: -6
            visible: page.description !== ""
            text: page.description
            color: Colors.secondaryText
            wrapMode: Text.Wrap
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !grid.visible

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
                    text: qsTr("Couldn't reach %1").arg(page.host.addons.repository)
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
                text: page.host.searching ? qsTr("No addons match your search.") : qsTr("No addons of this type yet.")
                color: Colors.secondaryText
            }
        }

        GridView {
            id: grid

            readonly property int columns: Math.max(1, Math.floor(width / 220))

            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: page.host.addons.state === "ready" && page.shown.length > 0
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            cellWidth: Math.floor(width / columns)
            cellHeight: cellWidth + 60
            model: page.shown
            ScrollBar.vertical: ScrollBar {}

            header: Item {
                width: grid.width
                // By page.home and not promo.visible, which is false whenever the page itself is hidden, as while an
                // addon is open: the header would collapse, and the view would come back past the card
                height: page.home ? promo.implicitHeight + 44 : 0

                PromoCard {
                    id: promo

                    anchors.top: parent.top
                    anchors.topMargin: 32
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    visible: page.home
                    host: page.host
                }
            }

            delegate: Item {
                id: cell

                required property var modelData
                required property int index
                property real rise
                // Just created; cleared on the next event loop pass
                property bool born: true

                width: grid.cellWidth
                height: grid.cellHeight
                Component.onCompleted: {
                    if (page.arriving)
                        arrive()
                    Qt.callLater(() => cell.born = false)
                }

                function arrive() {
                    opacity = 0
                    rise = 16
                    arrival.restart()
                }

                Connections {
                    target: page

                    function onArrivingChanged() {
                        if (page.arriving && cell.born)
                            cell.arrive()
                    }
                }

                // Staggered by index
                SequentialAnimation {
                    id: arrival

                    PauseAnimation {
                        duration: 80 + Math.min(cell.index, 11) * 30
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
                    anchors.fill: parent
                    anchors.rightMargin: 12
                    anchors.bottomMargin: 12
                    transform: Translate {
                        y: cell.rise
                    }
                    host: page.host
                    addon: cell.modelData
                    offer: page.host.action(cell.modelData)
                    busy: page.host.addons.busy.includes(cell.modelData.id)
                    onClicked: page.host.shown = cell.modelData
                }
            }
        }
    }
}
