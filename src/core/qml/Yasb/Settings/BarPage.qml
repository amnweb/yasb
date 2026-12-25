pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.AppWindow
import Yasb.Cloud

PageContent {
    id: page

    required property ConfigEditor config
    readonly property var options: config.options
    readonly property string lengthKind: options.length === "auto" ? "auto"
        : typeof options.length === "string" ? "percent" : "pixels"

    signal renameRequested()

    function convertLength(kind: string): var {
        const length = parseInt(options.length)
        if (kind === "auto")
            return "auto"
        if (kind === "pixels")
            return percentToPixels(lengthKind === "percent" ? length : 100)
        return lengthKind === "pixels" ? `${Math.max(1, Math.min(100, Math.round(length / config.edgeLength * 100)))}%` : "100%"
    }

    function percentToPixels(percent: int): int {
        return Math.round(config.edgeLength * percent / 100)
    }

    component Card: SettingCard {
        Layout.fillWidth: true
    }

    component Margin: RowLayout {
        id: margin

        required property string side
        required property string name

        Layout.preferredHeight: 52
        Layout.leftMargin: 58
        Layout.rightMargin: 16

        Label {
            Layout.fillWidth: true
            text: margin.name
        }

        NumberBox {
            Accessible.name: margin.name
            number: page.options.margin[margin.side]
            onEntered: number => page.config.setPart("margin", margin.side, number)
        }
    }

    component Dropdown: ComboBox {
        id: dropdown

        required property string current

        signal selected(value: string)

        Layout.preferredWidth: 240
        textRole: "text"
        valueRole: "value"
        currentValue: current
        popup.y: -popup.contentHeight / 4
        popup.background: MenuBackground {}
        onActivated: {
            if (currentValue !== current)
                selected(currentValue)
            // Back to the old value if the save failed
            currentValue = Qt.binding(() => dropdown.current)
        }
    }

    // Waits for the last click
    component NumberBox: SpinBox {
        id: box

        required property int number

        signal entered(int number)

        function commit(): void {
            settle.stop()
            entered(value)
            value = Qt.binding(() => box.number)
        }

        Layout.preferredWidth: 240
        editable: true
        from: Math.min(0, number)
        to: 9999
        value: number
        textFromValue: value => String(value)
        valueFromText: text => parseInt(text) || 0
        onValueModified: settle.restart()
        onActiveFocusChanged: {
            if (!activeFocus && settle.running)
                commit()
        }

        Timer {
            id: settle

            interval: 500
            onTriggered: box.commit()
        }

        Connections {
            target: box.Window.window

            function onClosing() {
                if (settle.running)
                    box.commit()
            }
        }
    }

    PageContent.Heading {
        Layout.topMargin: 0
        text: qsTr("Appearance")
    }

    Card {
        glyph: "\uE771"
        heading: qsTr("Layout")
        description: qsTr("The look of the bar")

        // A disabled menu isn't hovered
        HoverHandler {
            id: layoutHover
        }

        Dropdown {
            Accessible.name: qsTr("Layout")
            enabled: !page.config.customLayout
            model: page.config.layoutChoices
            current: page.config.layout
            onSelected: value => page.config.setOption("layout", value)
            ToolTip.visible: page.config.customLayout && layoutHover.hovered
            ToolTip.delay: 500
            ToolTip.text: qsTr("This bar uses a custom layout. To change it, edit config.yaml.")
        }
    }

    Card {
        glyph: "\uE790"
        heading: qsTr("Theme")
        description: qsTr("Colors and fonts of the bar and its widgets")

        Dropdown {
            Accessible.name: qsTr("Theme")
            model: page.config.themeChoices
            current: page.config.theme
            onSelected: value => page.config.setOption("theme", value)
        }
    }

    Card {
        glyph: "\uE727"
        heading: qsTr("Blur")
        description: page.config.backdropSupported ? qsTr("Blur the background behind the bar")
            : qsTr("Requires Windows 11")

        Switch {
            Accessible.name: qsTr("Blur")
            enabled: page.config.backdropSupported
            checked: page.options.backdrop
            onToggled: page.config.setOption("backdrop", checked)
        }
    }

    Card {
        glyph: "\uE786"
        heading: qsTr("Animation")
        description: qsTr("The effect when the bar shows or hides")

        Dropdown {
            Accessible.name: qsTr("Animation")
            model: [
                { value: "slide", text: qsTr("Slide") },
                { value: "fade", text: qsTr("Fade") },
                { value: "none", text: qsTr("None") }
            ]
            current: page.options.animation.type
            onSelected: value => page.config.setPart("animation", "type", value)
        }
    }

    PageContent.Heading {
        text: qsTr("Position and size")
    }

    Card {
        glyph: "\uE7C2"
        heading: qsTr("Position")
        description: qsTr("The screen edge the bar is on")

        Dropdown {
            Accessible.name: qsTr("Position")
            model: [
                { value: "top", text: qsTr("Top") },
                { value: "bottom", text: qsTr("Bottom") },
                { value: "left", text: qsTr("Left") },
                { value: "right", text: qsTr("Right") }
            ]
            current: page.options.edge
            onSelected: value => page.config.setOption("edge", value)
        }
    }

    Card {
        glyph: "\uE7F4"
        heading: qsTr("Screens")
        description: qsTr("The screens the bar is on")

        Dropdown {
            Accessible.name: qsTr("Screens")
            model: page.config.screenChoices
            current: page.config.screens
            onSelected: value => page.config.setOption("screens", value)
        }
    }

    Card {
        glyph: "\uE8E3"
        heading: qsTr("Alignment")
        description: page.options.length === "100%" ? qsTr("Not available when the length is 100%")
            : qsTr("Position of the bar along the screen edge")

        Dropdown {
            Accessible.name: qsTr("Alignment")
            enabled: page.options.length !== "100%"
            model: page.options.vertical ? [
                { value: "top", text: qsTr("Top") },
                { value: "center", text: qsTr("Center") },
                { value: "bottom", text: qsTr("Bottom") }
            ] : [
                { value: "left", text: qsTr("Left") },
                { value: "center", text: qsTr("Center") },
                { value: "right", text: qsTr("Right") }
            ]
            current: page.options.align
            onSelected: value => page.config.setOption("align", value)
        }
    }

    Card {
        glyph: "\uECC6"
        heading: qsTr("Length")
        description: qsTr("Length of the bar along the screen edge")

        RowLayout {
            Layout.fillWidth: false
            Layout.fillHeight: false
            Layout.preferredWidth: 240
            spacing: 8

            NumberBox {
                Layout.fillWidth: true
                Accessible.name: qsTr("Length")
                visible: page.lengthKind !== "auto"
                from: 1
                to: page.lengthKind === "percent" ? 100 : 99999
                number: page.lengthKind === "auto" ? 1 : parseInt(page.options.length)
                onEntered: number => page.config.setOption("length", page.lengthKind === "percent" ? `${number}%` : number)
            }

            Dropdown {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Accessible.name: qsTr("Length unit")
                model: [
                    { value: "percent", text: qsTr("Percent") },
                    { value: "pixels", text: qsTr("Pixels") },
                    { value: "auto", text: qsTr("Auto") }
                ]
                current: page.lengthKind
                onSelected: value => page.config.setOption("length", page.convertLength(value))
            }
        }
    }

    Card {
        glyph: "\uEDA8"
        heading: qsTr("Thickness")
        description: page.options.vertical ? qsTr("Width of the bar in pixels") : qsTr("Height of the bar in pixels")

        NumberBox {
            Accessible.name: qsTr("Thickness")
            number: page.options.thickness
            onEntered: number => page.config.setOption("thickness", number)
        }
    }

    ExpandingCard {
        Layout.fillWidth: true
        glyph: "\uE799"
        heading: qsTr("Margin")
        description: qsTr("Space around the bar in pixels")

        Margin {
            side: "top"
            name: qsTr("Top")
        }

        Margin {
            side: "bottom"
            name: qsTr("Bottom")
        }

        Margin {
            side: "left"
            name: qsTr("Left")
        }

        Margin {
            side: "right"
            name: qsTr("Right")
        }
    }

    PageContent.Heading {
        text: qsTr("Behavior")
    }

    Card {
        glyph: "\uE718"
        heading: qsTr("Always on top")
        description: qsTr("Keep the bar above other windows")

        Switch {
            Accessible.name: qsTr("Always on top")
            checked: page.options.always_on_top
            onToggled: page.config.setOption("always_on_top", checked)
        }
    }

    Card {
        glyph: "\uE740"
        heading: qsTr("Hide on fullscreen")
        description: page.options.always_on_top
            ? qsTr("Hide the bar while an app is fullscreen")
            : qsTr("Requires Always on top")

        Switch {
            Accessible.name: qsTr("Hide on fullscreen")
            enabled: page.options.always_on_top
            checked: page.options.always_on_top && page.options.hide_on_fullscreen
            onToggled: page.config.setOption("hide_on_fullscreen", checked)
        }
    }

    Card {
        glyph: "\uED1A"
        heading: qsTr("Auto-hide")
        description: qsTr("Automatically hide the bar")

        Dropdown {
            Accessible.name: qsTr("Auto-hide")
            model: [
                { value: "never", text: qsTr("Never") },
                { value: "always", text: qsTr("Always") },
                { value: "maximized", text: qsTr("When a window is maximized") }
            ]
            current: page.options.auto_hide
            onSelected: value => page.config.setOption("auto_hide", value)
        }
    }

    Card {
        id: reserveSpace

        // Set by hand, it can be on with "maximized"
        readonly property bool possible: page.options.auto_hide === "never"
            || page.options.auto_hide === "maximized" && page.options.reserve_space

        glyph: "\uE737"
        heading: qsTr("Reserve space")
        description: possible ? qsTr("Keep maximized windows from covering the bar")
            : qsTr("Not available with Auto-hide")

        Switch {
            Accessible.name: qsTr("Reserve space")
            enabled: reserveSpace.possible
            checked: page.options.auto_hide !== "always" && page.options.reserve_space
            onToggled: page.config.setOption("reserve_space", checked)
        }
    }

    PageContent.Heading {
        text: qsTr("Manage")
    }

    Card {
        glyph: "\uE7E8"
        heading: qsTr("Show bar")
        description: qsTr("Turn this bar on or off")

        Switch {
            Accessible.name: qsTr("Show bar")
            checked: page.options.enabled
            onToggled: page.config.setOption("enabled", checked)
        }
    }

    Card {
        glyph: "\uE8AC"
        heading: qsTr("Name")
        description: page.config.bar

        Button {
            Layout.preferredWidth: 120
            text: qsTr("Rename")
            onClicked: page.renameRequested()
        }
    }

    Card {
        glyph: "\uE74D"
        heading: qsTr("Delete bar")
        description: page.config.bars.length > 1 ? qsTr("Remove this bar and its settings")
            : qsTr("You can't delete the only bar")

        Button {
            Layout.preferredWidth: 120
            enabled: page.config.bars.length > 1
            text: qsTr("Delete")
            onClicked: deleteDialog.open()
        }
    }

    Dialog {
        id: deleteDialog

        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 420
        modal: true
        popupType: Popup.Item
        title: qsTr("Delete %1?").arg(page.config.bar)
        onClosed: {
            if (result === Dialog.Accepted)
                page.config.deleteBar()
        }

        Label {
            width: deleteDialog.availableWidth
            text: qsTr("This bar and its settings will be removed.")
            wrapMode: Text.Wrap
        }

        footer: DialogButtonBox {
            defaultButton: deleteButton

            Button {
                id: deleteButton

                text: qsTr("Delete")
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }

            Button {
                text: qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }
    }
}
