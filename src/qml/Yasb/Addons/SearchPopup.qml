pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts
import Yasb.AppWindow

// Shows matching search terms and addons below the search box
Popup {
    id: popup

    required property AddonsState host
    required property SearchField field
    // The item that is blurred behind the popup
    required property Item behind
    readonly property string typed: field.text.trim().toLowerCase()

    y: field.height
    width: field.width
    topPadding: 1
    bottomPadding: 3
    leftPadding: 1
    rightPadding: 1
    closePolicy: Popup.CloseOnPressOutsideParent

    // Returns up to 3 search terms followed by addons, with 8 rows in total
    function suggest(): var {
        const found = host.find(typed)
        const counts = {}
        for (const addon of found) {
            const text = `${addon.title} ${addon.description}`.toLowerCase()
            for (const word of new Set(text.match(/[a-z]{4,}/g))) {
                if (word !== typed && word.startsWith(typed))
                    counts[word] = (counts[word] ?? 0) + 1
            }
        }
        const words = Object.keys(counts).sort((a, b) => counts[b] - counts[a]).slice(0, 3)
        const titled = found.filter(addon => addon.title.toLowerCase().includes(typed))
        return [...words, ...new Set([...titled, ...found])].slice(0, 8)
    }

    function pick(row: var) {
        close()
        if (typeof row === "string") {
            host.showAuthor("")
            host.query = row
        } else {
            host.shown = row
        }
        field.text = host.query
    }

    function search() {
        if (typed !== "")
            pick(field.text.trim())
    }

    function escapeText(text: string): string {
        return text.replace(/&/g, "&amp;").replace(/</g, "&lt;")
    }

    // Highlights the typed text in bold
    function mark(text: string): string {
        const start = text.toLowerCase().indexOf(typed)
        if (start < 0)
            return escapeText(text)
        const end = start + typed.length
        return `${escapeText(text.slice(0, start))}<b>${escapeText(text.slice(start, end))}</b>${escapeText(text.slice(end))}`
    }

    Connections {
        target: popup.field

        function onTextEdited() {
            list.model = popup.typed === "" ? [] : popup.suggest()
            list.currentIndex = -1
            popup.visible = list.count > 0
        }

        // The text can also be cleared with Escape or the clear button
        function onTextChanged() {
            if (popup.field.text === "")
                popup.close()
        }

        function onAccepted() {
            if (popup.visible && list.currentIndex >= 0)
                popup.pick(list.model[list.currentIndex])
            else
                popup.search()
        }

        function onSearchButtonPressed() {
            popup.search()
        }

        function onActiveFocusChanged() {
            if (!popup.field.activeFocus)
                popup.close()
        }
    }

    contentItem: ListView {
        id: list

        implicitHeight: contentHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        highlightMoveDuration: 0

        delegate: ItemDelegate {
            id: row

            required property var modelData
            readonly property bool word: typeof modelData === "string"
            readonly property string title: word ? modelData : modelData.title

            width: ListView.view.width
            height: 58
            leftPadding: 15
            rightPadding: 15
            focusPolicy: Qt.NoFocus
            highlighted: ListView.isCurrentItem
            Accessible.name: title
            onClicked: popup.pick(modelData)

            contentItem: RowLayout {
                spacing: 12

                RoundedImage {
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 40
                    source: row.word ? "" : row.modelData.cover
                    fill: row.word ? "#000000" : Colors.subtleFill
                    glyph: row.word ? "\uE721" : popup.host.typeGlyph(row.modelData.type)
                    glyphColor: row.word ? "#ffffff" : Colors.secondaryText
                }

                ColumnLayout {
                    spacing: 4

                    Label {
                        Layout.fillWidth: true
                        text: popup.mark(row.title)
                        textFormat: Text.StyledText
                        font.pixelSize: 14
                        elide: Text.ElideRight
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: !row.word
                        text: row.word ? "" : popup.host.typeName(row.modelData.type)
                        font.pixelSize: 12
                        color: Colors.secondaryText
                    }
                }
            }
        }
    }

    background: Item {
        RectangularShadow {
            anchors.fill: parent
            radius: 8
            blur: 16
            offset.y: 8
            color: Colors.dark ? "#42000000" : "#24000000"
        }

        Rectangle {
            id: base

            anchors.fill: parent
            bottomLeftRadius: 8
            bottomRightRadius: 8
            color: Colors.dark ? "#2c2c2c" : "#f9f9f9"
            layer.enabled: true
        }

        // Same as AcrylicBackgroundFillColorDefaultBrush in WinUI
        MultiEffect {
            readonly property real luminosity: Colors.dark ? 0.96 : 0.85
            readonly property real tint: Colors.dark ? 0.1725 : 0.9882
            readonly property real tintOpacity: Colors.dark ? 0.15 : 0

            anchors.fill: parent
            source: ShaderEffectSource {
                sourceItem: popup.behind
                sourceRect: Qt.rect(popup.field.x - popup.behind.x, popup.field.y + popup.y - popup.behind.y,
                    popup.width, popup.height)
            }
            autoPaddingEnabled: false
            blurEnabled: true
            blurMax: 64
            blur: 1
            blurMultiplier: 0.4
            contrast: -luminosity
            brightness: luminosity * (tint - 0.5)
            saturation: (1 - tintOpacity) / (1 - luminosity) - 1
            maskEnabled: true
            maskSource: base
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1
        }

        Rectangle {
            anchors.fill: parent
            bottomLeftRadius: 8
            bottomRightRadius: 8
            color: "transparent"
            border.color: Colors.dark ? "#33000000" : "#0f000000"
        }
    }
}
