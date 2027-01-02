pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Window {
    id: window

    // True if Windows draws Mica behind the window
    property bool mica: false
    property url iconSource
    readonly property int titleBarHeight: 48
    property bool canGoBack: false
    property bool searchVisible: true
    // An item that covers the title bar, for example an open popup
    property Item titleBarCover: null
    property alias searchText: search.text
    property alias searchPlaceholder: search.placeholderText
    required property int searchMaximumLength
    readonly property alias searchField: search
    property alias titleBarItems: trailing.data

    property bool maximizeHovered: false
    property bool maximizePressed: false

    signal back()

    color: mica ? "transparent" : palette.window

    // Returns "maximize", "client" or "caption"
    function titleBarPart(x: real, y: real): string {
        if (titleBarCover?.contains(titleBarCover.mapFromItem(null, x, y)))
            return "client"
        if (maximizeButton.contains(maximizeButton.mapFromItem(null, x, y)))
            return "maximize"
        for (const item of [backButton, search, minimizeButton, closeButton].concat(Array.from(trailing.children))) {
            if (item.visible && item.contains(item.mapFromItem(null, x, y)))
                return "client"
        }
        return "caption"
    }

    component CaptionButton: AbstractButton {
        id: captionButton

        property string glyph
        property bool redOnHover: false
        property bool looksHovered: hovered
        property bool looksPressed: pressed

        implicitWidth: 46
        implicitHeight: window.titleBarHeight
        hoverEnabled: true

        background: Rectangle {
            color: captionButton.redOnHover && (captionButton.looksHovered || captionButton.looksPressed)
                ? (captionButton.looksPressed ? Qt.alpha("#c42b1c", 0.9) : "#c42b1c")
                : captionButton.looksPressed ? Colors.subtlePressed
                : captionButton.looksHovered ? Colors.subtleFill
                : "transparent"

            Behavior on color {
                ColorAnimation {
                    duration: 83
                }
            }
        }

        contentItem: Text {
            text: captionButton.glyph
            font.family: "Segoe Fluent Icons"
            font.pixelSize: 10
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            renderType: Text.CurveRendering
            color: captionButton.redOnHover && (captionButton.looksHovered || captionButton.looksPressed) ? "#ffffff"
                : window.active ? palette.windowText : Colors.disabledText
            opacity: captionButton.redOnHover && captionButton.looksPressed ? 0.7 : 1
        }
    }

    Item {
        id: titleBar

        z: 1
        width: parent.width
        height: window.titleBarHeight

        RowLayout {
            id: leading

            anchors.left: parent.left
            anchors.leftMargin: 2
            anchors.verticalCenter: parent.verticalCenter
            spacing: 0

            Item {
                Layout.preferredWidth: window.canGoBack ? 44 : 0
                Layout.preferredHeight: window.titleBarHeight

                Behavior on Layout.preferredWidth {
                    NumberAnimation {
                        duration: 200
                        easing.type: Easing.OutCubic
                    }
                }

                Button {
                    id: backButton

                    anchors.verticalCenter: parent.verticalCenter
                    anchors.right: parent.right
                    anchors.rightMargin: 2
                    width: 40
                    height: search.height
                    flat: true
                    enabled: window.canGoBack
                    opacity: window.canGoBack ? 1 : 0
                    visible: opacity > 0
                    ToolTip.visible: hovered
                    ToolTip.delay: 500
                    ToolTip.text: qsTr("Back")
                    onClicked: window.back()

                    contentItem: Label {
                        text: "\uE72B"
                        font.family: "Segoe Fluent Icons"
                        font.pixelSize: 12
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }

                    Behavior on opacity {
                        NumberAnimation {
                            duration: 200
                            easing.type: Easing.OutCubic
                        }
                    }
                }
            }

            Image {
                Layout.leftMargin: 14
                source: window.iconSource
                sourceSize: Qt.size(16, 16)
            }

            Label {
                Layout.leftMargin: 16
                text: window.title
                font.pixelSize: 12
            }
        }

        Row {
            id: trailing

            anchors.right: captionButtons.left
            anchors.rightMargin: 48
            anchors.verticalCenter: parent.verticalCenter
            spacing: 4
        }

        Row {
            id: captionButtons

            anchors.top: parent.top
            anchors.right: parent.right

            CaptionButton {
                id: minimizeButton

                glyph: "\uE921"
                onClicked: window.showMinimized()
            }

            CaptionButton {
                id: maximizeButton

                glyph: window.visibility === Window.Maximized || window.visibility === Window.FullScreen ? "\uE923" : "\uE922"
                looksHovered: window.maximizeHovered
                looksPressed: window.maximizePressed
            }

            CaptionButton {
                id: closeButton

                glyph: "\uE8BB"
                redOnHover: true
                onClicked: window.close()
            }
        }

        SearchField {
            id: search

            anchors.centerIn: parent
            height: 32
            visible: window.searchVisible
            width: Math.min(580, 2 * Math.min(parent.width / 2 - leading.x - leading.width - 8, trailing.x - 8 - parent.width / 2))
            // Qt keeps the focus on the clear button after a click
            onClearButtonPressed: contentItem.forceActiveFocus()

            contentItem: Field {
                text: search.text
                placeholderText: search.placeholderText
                maximumLength: window.searchMaximumLength
                background: null
                leftPadding: 0
                rightPadding: 0
                topPadding: 0
                bottomPadding: 0
            }
        }
    }
}
