pragma ComponentBehavior: Bound

import QtQml.Models
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes
import QtQuick.Templates as T
import Yasb
import Yasb.AppWindow
import Yasb.Cloud
import Yasb.Setup as Setup

PageContent {
    id: page

    required property ConfigEditor config
    property point pointer
    property real scrollSpeed: 0

    readonly property ListModel rows: ListModel {}
    readonly property T.ScrollBar scrollBar: ScrollBar.vertical

    readonly property Setup.Choices setup: Setup.Choices {
        manifests: page.config.manifests
    }

    function slotRow(name: string): var {
        return { kind: "slot", name, title: "", description: "", icon: "" }
    }

    function emptyRow(): var {
        return { kind: "empty", name: "", title: "", description: "", icon: "" }
    }

    function widgetRow(name: string, manifests: var): var {
        const { title, description } = manifests[name]
        const icon = setup.offered.find(widget => widget[0].toLowerCase() === name.toLowerCase())?.[1] ?? "\uEA86"
        return { kind: "widget", name, title, description, icon }
    }

    function refresh(): void {
        const manifests = config.manifests
        const now = []
        for (const slot of config.slots) {
            now.push(slotRow(slot.name), ...slot.widgets.map(name => widgetRow(name, manifests)))
            if (slot.widgets.length === 0)
                now.push(emptyRow())
        }
        // Rows that stay the same keep their animations
        const same = now.length === rows.count
            && now.every((row, index) => Object.keys(row).every(key => row[key] === rows.get(index)[key]))
        if (same)
            return
        rows.clear()
        for (const row of now)
            rows.append(row)
    }

    function save(): void {
        const widgets = {}
        let slot
        for (let index = 0; index < rows.count; index++) {
            const row = rows.get(index)
            if (row.kind === "slot") {
                slot = row.name
                widgets[slot] = []
            } else if (row.kind === "widget") {
                widgets[slot].push(row.name)
            }
        }
        config.setWidgets(widgets)
    }

    // Returns where the row at `index` is then
    function updateEmptySlots(index: int): int {
        for (let row = rows.count - 1; row >= 0; row--) {
            const kind = rows.get(row).kind
            const next = row + 1 < rows.count ? rows.get(row + 1).kind : "slot"
            if (kind === "slot" && next === "slot") {
                rows.insert(row + 1, emptyRow())
                if (index > row)
                    index++
            } else if (kind === "empty" && (next === "widget" || rows.get(row - 1).kind === "widget")) {
                rows.remove(row, 1)
                if (index > row)
                    index--
            }
        }
        return index
    }

    function move(from: int, to: int): int {
        if (to < 1 || to >= rows.count || to === from)
            return from
        rows.move(from, to, 1)
        return updateEmptySlots(to)
    }

    function add(slot: string, name: string): void {
        let index = 0
        while (!(rows.get(index).kind === "slot" && rows.get(index).name === slot))
            index++
        index++
        while (index < rows.count && rows.get(index).kind !== "slot")
            index++
        rows.insert(index, widgetRow(name, config.manifests))
        updateEmptySlots(index)
    }

    function availableWidgets(): var {
        const manifests = config.manifests
        const shown = new Set()
        for (let index = 0; index < rows.count; index++) {
            if (rows.get(index).kind === "widget")
                shown.add(rows.get(index).name.toLowerCase())
        }
        return config.allWidgets.filter(name => !shown.has(name.toLowerCase())).map(name => widgetRow(name, manifests))
    }

    function dragTo(point: point): void {
        pointer = point
        const edge = 48
        const y = scrollBar.mapFromItem(null, point).y
        const depth = y < edge ? y - edge : y > scrollBar.height - edge ? y - scrollBar.height + edge : 0
        scrollSpeed = Math.max(-edge, Math.min(edge, depth)) * 12
        const target = list.indexAt(list.width / 2, list.contentItem.mapFromItem(null, point).y)
        // Into the empty slot above, not over this title
        if (target > 0 && target < list.dragged && rows.get(target).kind === "slot" && rows.get(target - 1).kind === "empty")
            return
        list.dragged = move(list.dragged, target)
    }

    Component.onCompleted: refresh()

    Connections {
        target: page.config

        function onChanged() {
            page.refresh()
        }
    }

    Label {
        visible: page.config.slots.length === 0
        text: qsTr("This bar has no slots in config.yaml")
    }

    Button {
        Layout.topMargin: 8
        visible: page.config.slots.length === 0
        text: qsTr("Open config.yaml")
        onClicked: page.config.openConfig()
    }

    ListView {
        id: list

        property int dragged: -1

        Layout.fillWidth: true
        Layout.preferredHeight: contentHeight
        interactive: false
        spacing: 4
        model: page.rows

        add: Transition {
            NumberAnimation {
                property: "opacity"
                from: 0
                to: 1
                duration: 150
            }
        }

        remove: Transition {
            NumberAnimation {
                property: "opacity"
                to: 0
                duration: 150
            }
        }

        move: Transition {
            NumberAnimation {
                property: "y"
                duration: 150
                easing.type: Easing.OutCubic
            }
        }

        displaced: Transition {
            NumberAnimation {
                property: "y"
                duration: 150
                easing.type: Easing.OutCubic
            }
        }

        delegate: DelegateChooser {
            role: "kind"

            DelegateChoice {
                roleValue: "slot"

                Item {
                    id: header

                    required property int index
                    required property string name

                    width: ListView.view.width
                    implicitHeight: headerRow.implicitHeight + (index === 0 ? 0 : 16) + 4

                    RowLayout {
                        id: headerRow

                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 4

                        Label {
                            Layout.fillWidth: true
                            text: header.name
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }

                        Button {
                            text: qsTr("Add widgets")
                            onClicked: addDialog.openFor(header.name)
                        }
                    }
                }
            }

            DelegateChoice {
                roleValue: "empty"

                Shape {
                    id: box

                    width: ListView.view.width
                    height: 69

                    ShapePath {
                        strokeColor: Colors.tertiaryText
                        strokeStyle: ShapePath.DashLine
                        dashPattern: [4, 4]
                        fillColor: "transparent"

                        PathRectangle {
                            x: 0.5
                            y: 0.5
                            width: box.width - 1
                            height: box.height - 1
                            radius: 4
                        }
                    }

                    Caption {
                        anchors.centerIn: parent
                        text: qsTr("Drag a widget here")
                    }
                }
            }

            DelegateChoice {
                roleValue: "widget"

                Setup.WidgetCard {
                    id: card

                    required property int index
                    required property var model

                    width: ListView.view.width
                    description: line.elidedText
                    z: dragging ? 1 : 0
                    onDraggingChanged: {
                        list.dragged = dragging ? index : -1
                        if (!dragging) {
                            page.scrollSpeed = 0
                            page.save()
                        }
                    }
                    // The file changed during a drag
                    Component.onDestruction: {
                        if (dragging) {
                            list.dragged = -1
                            page.scrollSpeed = 0
                        }
                    }
                    onDragPointChanged: {
                        if (dragging)
                            page.dragTo(dragPoint)
                    }
                    onRemoveRequested: {
                        page.rows.remove(index, 1)
                        page.updateEmptySlots(0)
                        page.save()
                    }
                    onMoveRequested: step => {
                        page.move(index, index + step)
                        page.save()
                    }

                    TextMetrics {
                        id: line

                        text: card.model.description
                        font.family: card.font.family
                        font.pixelSize: 12
                        elide: Text.ElideRight
                        // The grip, icon, button and spacing
                        elideWidth: card.availableWidth - 122
                    }
                }
            }
        }
    }

    FrameAnimation {
        running: list.dragged >= 0 && page.scrollSpeed !== 0
        onTriggered: {
            const bar = page.scrollBar
            const step = page.scrollSpeed * frameTime * bar.size / bar.height
            bar.position = Math.max(0, Math.min(1 - bar.size, bar.position + step))
            page.dragTo(page.pointer)
        }
    }

    Dialog {
        id: addDialog

        property string slot
        readonly property ListModel candidates: ListModel {}
        property int checkedCount: 0
        property string query: ""
        readonly property int matchCount: {
            let found = 0
            for (let index = 0; index < candidates.count; index++) {
                const candidate = candidates.get(index)
                if (matches(candidate.title, candidate.description))
                    found++
            }
            return found
        }

        function matches(title: string, description: string): bool {
            return query === "" || title.toLowerCase().includes(query) || description.toLowerCase().includes(query)
        }

        function openFor(name: string): void {
            slot = name
            checkedCount = 0
            search.clear()
            candidates.clear()
            for (const { name, title, description, icon } of page.availableWidgets())
                candidates.append({ name, title, description, glyph: icon, picked: false })
            candidateList.positionViewAtBeginning()
            open()
            search.forceActiveFocus()
        }

        onQueryChanged: candidateList.positionViewAtBeginning()

        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 520
        modal: true
        popupType: Popup.Item
        title: qsTr("Add widgets to %1").arg(slot)
        header: Label {
            text: addDialog.title
            font.pixelSize: 16
            font.bold: true
            leftPadding: 24
            rightPadding: 0
            topPadding: 12
            bottomPadding: 0
        }
        footer: DialogButtonBox {
            defaultButton: addButton

            Button {
                id: addButton

                text: qsTr("Add")
                enabled: addDialog.checkedCount > 0
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }

            Button {
                text: qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }

        onAccepted: {
            for (let index = 0; index < candidates.count; index++) {
                const candidate = candidates.get(index)
                if (candidate.picked)
                    page.add(slot, candidate.name)
            }
            page.save()
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 12

            TextField {
                id: search

                Layout.fillWidth: true
                visible: addDialog.candidates.count > 0
                placeholderText: qsTr("Search widgets")
                onTextChanged: addDialog.query = text.trim().toLowerCase()
            }

            Caption {
                Layout.fillWidth: true
                text: addDialog.candidates.count === 0 ? qsTr("All widgets are already on the bar")
                    : addDialog.matchCount === 0 ? qsTr("No widgets found")
                    : qsTr("New widgets are added after the existing ones")
            }

            ListView {
                id: candidateList

                // Keeps the dialog's size during a search
                property real fullHeight: 0

                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(fullHeight, 300)
                clip: true
                model: addDialog.candidates
                ScrollBar.vertical: ScrollBar {}
                onContentHeightChanged: {
                    if (addDialog.query === "")
                        fullHeight = contentHeight
                }

                delegate: CheckDelegate {
                    id: candidate

                    required property int index
                    required property string title
                    required property string description
                    required property string glyph
                    required property bool picked
                    // Not `visible`, which follows the dialog
                    readonly property bool matched: addDialog.matches(title, description)

                    width: ListView.view.width
                    height: matched ? implicitHeight : 0
                    visible: matched
                    // For screen readers
                    text: title
                    checked: picked
                    onToggled: {
                        addDialog.candidates.setProperty(index, "picked", checked)
                        addDialog.checkedCount += checked ? 1 : -1
                    }

                    contentItem: RowLayout {
                        spacing: 14

                        Label {
                            Layout.preferredWidth: 20
                            text: candidate.glyph
                            font.family: "Segoe Fluent Icons"
                            font.pixelSize: 16
                            horizontalAlignment: Text.AlignHCenter
                            Accessible.ignored: true
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.rightMargin: candidate.indicator.width + candidate.spacing
                            spacing: 0

                            Label {
                                Layout.fillWidth: true
                                text: candidate.title
                                elide: Text.ElideRight
                            }

                            Caption {
                                Layout.fillWidth: true
                                text: candidate.description
                                elide: Text.ElideRight
                                wrapMode: Text.NoWrap
                            }
                        }
                    }
                }
            }
        }
    }
}
