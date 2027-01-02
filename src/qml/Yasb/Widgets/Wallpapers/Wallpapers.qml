pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Shapes
import Yasb
import Yasb.Bar
import Yasb.Themes

Item {
    id: wallpapers

    component Settings: QtObject {
        required property Theme theme

        // Folders with wallpapers, including their subfolders. Leave it empty to use your Pictures folder.
        property list<string> folders: []
        // The animation for changing the wallpaper. See the documentation of the Wallpapers service for all names.
        // Leave it empty for no animation.
        property string transition: ""
        // Duration of the animation in milliseconds. 0 turns it off.
        property int transitionDuration: 800
        // Commands that run in the background with cmd.exe after the wallpaper was changed and the animation has
        // finished. {image} is replaced by the path of the image, for example 'matugen image "{image}"' to create a
        // theme from it. If a command is still running from the last change, it isn't started again.
        property list<string> runAfter: []
        property string icon: "\ue7aa"
        property int iconSize: theme.bar.iconFont.pixelSize
        // A hotkey that opens the gallery, for example "alt+w", and the screen where it opens: active, cursor or
        // primary
        property string hotkey: ""
        // The screen on which the hotkey opens the gallery: active, cursor or primary
        property string hotkeyScreen: "active"

        property int thumbnailWidth: 200
        // landscape or portrait
        property string orientation: "portrait"
        property real selectedScale: 1.4
        property int spacing: 6
        property int cornerRadius: 0
        property color accentColor: theme.colors.accent
        property int animationDuration: 120
        // Duration of the animation that moves the thumbnails to their positions when the gallery opens, in
        // milliseconds
        property int openDuration: 450
        property real slideSpeed: 8
        property color textColor: theme.colors.text
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
        // Colors of thumbnails that are still loading and of the message shown if there are no wallpapers
        property color placeholderColor: Qt.alpha("#808080", 0.3)
        property color galleryTextColor: "#ffffff"
        // Text in the popup. By default it uses the font family of the theme.
        property font popupFont
        popupFont.family: theme.popup.font.family
        popupFont.pixelSize: 13
        // The width and the style of the context menu. Defaults to the theme.
        property int menuWidth: 200
        property color menuColor: theme.menu.background
        property color menuBorderColor: theme.menu.border
        property color menuTextColor: theme.colors.text
        property real menuRadius: theme.menu.radius
        property font menuFont: theme.menu.font
        // Duration of the menu's fade-in animation in milliseconds
        property int menuOpenDuration: theme.menu.openDuration
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: wallpapers.theme
    }

    readonly property bool dark: theme.dark
    readonly property int thumbnailHeight: Math.round(settings.orientation === "portrait" ? settings.thumbnailWidth * 16 / 9 : settings.thumbnailWidth * 9 / 16)

    // The thumbnail. It gets modelData ({path, name}) and index. PathView.itemScale is selectedScale in the center and
    // 1 at the sides.
    property Component thumbnail: Component {
        Item {
            id: card

            required property var modelData
            required property int index
            // itemScale is defined with PathAttribute. Qt attaches it at runtime, so qmllint doesn't know it.
            readonly property real growth: Number.isFinite(PathView.itemScale) ? PathView.itemScale : 1 // qmllint disable missing-property
            readonly property real nearness: Math.max(0, Math.min(1, (growth - 1) / Math.max(0.01, wallpapers.settings.selectedScale - 1)))
            readonly property real pixelRatio: Screen.devicePixelRatio || 1

            width: wallpapers.settings.thumbnailWidth
            height: wallpapers.thumbnailHeight
            scale: growth
            z: growth

            Rectangle {
                anchors.fill: parent
                radius: wallpapers.settings.cornerRadius
                color: wallpapers.settings.placeholderColor
                visible: picture.status !== Image.Ready
            }

            WallpaperThumbnail {
                id: made

                readonly property real ratio: card.pixelRatio * wallpapers.settings.selectedScale

                path: card.modelData.path
                size: Qt.size(Math.round(card.width * made.ratio), Math.round(card.height * made.ratio))
            }

            Image {
                id: picture

                anchors.fill: parent
                visible: false
                source: made.source
                asynchronous: true
            }

            Shape {
                anchors.fill: parent
                opacity: picture.status === Image.Ready ? 1 : 0
                visible: opacity > 0
                preferredRendererType: Shape.CurveRenderer

                Behavior on opacity {
                    NumberAnimation {
                        duration: 150
                    }
                }

                ShapePath {
                    strokeColor: "transparent"
                    fillItem: picture
                    // Adjust the pattern to the scale of the screen
                    fillTransform: PlanarTransform.fromScale(card.width * card.pixelRatio / Math.max(1, picture.implicitWidth),
                        card.height * card.pixelRatio / Math.max(1, picture.implicitHeight))

                    PathRectangle {
                        width: card.width
                        height: card.height
                        radius: wallpapers.settings.cornerRadius
                    }
                }
            }

            Rectangle {
                anchors.fill: parent
                radius: wallpapers.settings.cornerRadius
                color: Qt.alpha("#000000", 0.45 * (1 - card.nearness))
            }

            Rectangle {
                anchors.fill: parent
                radius: wallpapers.settings.cornerRadius
                color: "transparent"
                border.width: 2
                border.color: wallpapers.settings.accentColor
                opacity: card.nearness
            }
        }
    }

    // Keeps a reference, so that the garbage collector doesn't destroy the open gallery
    property Gallery opened: null

    // If the bar is rebuilt, for example because of a new theme, this widget is destroyed. Destroy the gallery as well,
    // or it would stay on the screen.
    Component.onDestruction: opened?.destroy()

    implicitWidth: label.width
    implicitHeight: label.height
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Wallpapers")
    Accessible.onPressAction: toggleGallery("")

    // Opens the gallery on the screen with this name, or on the one of the bar if the name is empty
    function toggleGallery(screenName: string) {
        if (opened) {
            opened.dismiss()
            return
        }
        library.refresh()
        const screen = Application.screens.find(item => item.name === screenName) ?? wallpapers.Screen
        const height = Math.round(wallpapers.thumbnailHeight * wallpapers.settings.selectedScale) + 48
        opened = gallery.createObject(null, {
            screenName: screen.name,
            area: Qt.rect(screen.virtualX, screen.virtualY + Math.round((screen.height - height) / 2), screen.width, height)
        }) as Gallery
    }

    WallpaperLibrary {
        id: library

        folders: wallpapers.settings.folders
        transition: wallpapers.settings.transition
        transitionDuration: wallpapers.settings.transitionDuration
        onWallpaperSet: path => {
            for (let i = 0; i < runAfterCommands.count; i++) {
                const process = runAfterCommands.objectAt(i) as Process
                process.command = wallpapers.settings.runAfter[i].split("{image}").join(path)
                process.run()
            }
        }
    }

    Instantiator {
        id: runAfterCommands

        model: wallpapers.settings.runAfter

        // Creates a process for every command in runAfter
        delegate: Process {}
    }

    Hotkey {
        keys: wallpapers.settings.hotkey
        screen: wallpapers.settings.hotkeyScreen
        onActivated: screenName => wallpapers.toggleGallery(screenName)
    }

    Text {
        id: label

        x: Math.max(0, Math.round((parent.width - width) / 2))
        y: Math.round((parent.height - height) / 2)
        width: wallpapers.settings.iconSize
        height: wallpapers.settings.iconSize
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        text: wallpapers.settings.icon
        color: wallpapers.settings.textColor
        font.family: wallpapers.settings.iconFont.family
        font.weight: wallpapers.settings.iconFont.weight
        font.variableAxes: wallpapers.settings.iconFont.variableAxes
        font.pixelSize: wallpapers.settings.iconSize
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        onClicked: mouse => {
            if (mouse.button === Qt.LeftButton)
                wallpapers.toggleGallery("")
            else
                library.setRandomWallpaper()
        }
    }

    Component {
        id: gallery

        Gallery {}
    }

    // The gallery, a window with the width of the screen that shows the thumbnails in a carousel
    component Gallery: Window {
        id: window

        required property string screenName
        required property rect area
        property real reveal: 0
        // 0 if all thumbnails are behind the current wallpaper, 1 if they are at their positions
        property real spread: 0
        property bool sliding: false
        property bool moved: false
        // Start the animations with the first visible frame, because it takes a moment to show a new window
        property bool shown: false
        // The open context menu, or null
        property Window menu: null

        function openMenu(path: string, position: point) {
            menu?.close()
            const screen = carousel.Screen
            menu = menuComponent.createObject(null, {
                path: path,
                screens: library.screenCount(),
                position: position,
                area: Qt.rect(screen.virtualX, screen.virtualY, screen.width, screen.height)
            })
        }

        function fanOutOnce() {
            if (shown && spread === 0 && carousel.count > 0 && !fanOut.running && !fadeOut.running)
                fanOut.start()
        }

        function dismiss() {
            if (fadeOut.running)
                return
            fadeIn.stop()
            fanOut.stop()
            fadeOut.start()
        }

        function apply(path: string, screen: int) {
            // This fails while another transition is running. Keep the gallery open, so that the user can try again.
            if (screen < 0 ? library.setWallpaper(path) : library.setWallpaperOn(path, screen))
                dismiss()
        }

        function showCurrent() {
            sliding = false
            carousel.target = Math.max(0, library.currentIndex(screenName))
            carousel.place()
            Qt.callLater(() => sliding = true)
            fanOutOnce()
        }

        flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
        color: "transparent"
        x: area.x
        y: area.y
        width: area.width
        height: area.height

        Component.onCompleted: {
            visible = true
            requestActivate()
            if (library.images.length > 0)
                showCurrent()
        }

        onFrameSwapped: {
            if (shown)
                return
            shown = true
            fadeIn.start()
            fanOutOnce()
        }

        // While the context menu is open, it is the active window. When it closes, it decides whether the gallery
        // closes as well.
        onActiveChanged: {
            if (!active && !menu)
                dismiss()
        }

        onVisibleChanged: {
            if (visible)
                return
            wallpapers.opened = null
            destroy()
        }

        Component.onDestruction: menu?.destroy()

        Connections {
            target: library
            // Repeat this after the carousel has loaded the new list, because that resets its offset
            function onImagesChanged() {
                window.showCurrent()
                Qt.callLater(window.showCurrent)
            }
            function onCurrentChanged() {
                if (!window.moved)
                    window.showCurrent()
            }
        }

        NumberAnimation {
            id: fadeIn

            target: window
            property: "reveal"
            to: 1
            duration: wallpapers.settings.animationDuration
        }

        NumberAnimation {
            id: fanOut

            target: window
            property: "spread"
            to: 1
            duration: wallpapers.settings.openDuration
            easing.type: Easing.OutCubic
        }

        SequentialAnimation {
            id: fadeOut

            ParallelAnimation {
                NumberAnimation {
                    target: window
                    property: "spread"
                    to: 0
                    duration: wallpapers.settings.animationDuration * 2
                    easing.type: Easing.InCubic
                }

                NumberAnimation {
                    target: window
                    property: "reveal"
                    to: 0
                    duration: wallpapers.settings.animationDuration * 2
                    easing.type: Easing.InQuad
                }
            }

            ScriptAction {
                script: window.close()
            }
        }

        // Clicks go through a window where it is fully transparent
        Rectangle {
            anchors.fill: parent
            color: Qt.alpha("#000000", 0.01)
        }

        Item {
            anchors.fill: parent
            opacity: window.reveal

            PathView {
                id: carousel

                readonly property real step: wallpapers.settings.thumbnailWidth + wallpapers.settings.spacing
                readonly property real near: wallpapers.settings.thumbnailWidth * (wallpapers.settings.selectedScale + 1) / 2 + wallpapers.settings.spacing
                readonly property int fits: 2 * Math.ceil(Math.max(0, width / 2 - near) / step) + 5
                readonly property real side: Math.max(0, 0.5 - 1 / Math.max(1, pathItemCount))
                readonly property real reach: Math.max(0, pathItemCount / 2 - 1) * step
                readonly property int page: Math.max(1, Math.floor((width / 2 - near) / step) + 1)
                // Never exactly 0, because the thumbnails have no scale on a path without length
                readonly property real open: Math.max(0.001, window.spread)
                // Continues after the last wallpaper, so that the carousel always turns in the shorter direction
                property real target: 0
                property real position: target
                readonly property int selected: count > 0 ? (Math.round(target) % count + count) % count : -1

                Behavior on position {
                    enabled: window.sliding

                    SmoothedAnimation {
                        velocity: wallpapers.settings.slideSpeed
                    }
                }

                function selectedPath(): string {
                    return selected >= 0 ? library.images[selected].path : ""
                }

                // While a key is held down, the target is at most one step ahead. This keeps the speed constant and
                // stops the carousel when the key is released.
                function move(steps: int, held: bool) {
                    window.moved = true
                    if (count > 0 && !(held && Math.abs(target - position) >= 1))
                        target += steps
                }

                function select(index: int) {
                    window.moved = true
                    if (count === 0)
                        return
                    const ahead = ((index - selected) % count + count) % count
                    target += ahead > count / 2 ? ahead - count : ahead
                }

                // PathView places item i at (i + offset) / pathItemCount
                function place() {
                    if (count > 0)
                        offset = ((pathItemCount / 2 - position) % count + count) % count
                }

                onPositionChanged: place()
                onPathItemCountChanged: place()

                objectName: "wallpapers"
                anchors.fill: parent
                focus: true
                interactive: false
                model: library.images
                delegate: wallpapers.thumbnail
                pathItemCount: Math.min(count, fits)
                highlightRangeMode: PathView.NoHighlightRange

                path: Path {
                    startX: carousel.width / 2 - (carousel.near + carousel.reach) * carousel.open
                    startY: carousel.height / 2

                    PathAttribute { name: "itemScale"; value: 1 }
                    PathLine { x: carousel.width / 2 - carousel.near * carousel.open; y: carousel.height / 2 }
                    PathPercent { value: carousel.side }
                    PathAttribute { name: "itemScale"; value: 1 }
                    PathLine { x: carousel.width / 2; y: carousel.height / 2 }
                    PathPercent { value: 0.5 }
                    PathAttribute { name: "itemScale"; value: wallpapers.settings.selectedScale }
                    PathLine { x: carousel.width / 2 + carousel.near * carousel.open; y: carousel.height / 2 }
                    PathPercent { value: 1 - carousel.side }
                    PathAttribute { name: "itemScale"; value: 1 }
                    PathLine { x: carousel.width / 2 + (carousel.near + carousel.reach) * carousel.open; y: carousel.height / 2 }
                    PathAttribute { name: "itemScale"; value: 1 }
                }

                Keys.onEscapePressed: window.dismiss()
                Keys.onReturnPressed: if (selectedPath()) window.apply(selectedPath(), -1)
                Keys.onEnterPressed: if (selectedPath()) window.apply(selectedPath(), -1)
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Left)
                        move(-1, event.isAutoRepeat)
                    else if (event.key === Qt.Key_Right)
                        move(1, event.isAutoRepeat)
                    else if (event.key === Qt.Key_PageUp)
                        move(-page, event.isAutoRepeat)
                    else if (event.key === Qt.Key_PageDown)
                        move(page, event.isAutoRepeat)
                    else if (event.key === Qt.Key_Home)
                        select(0)
                    else if (event.key === Qt.Key_End)
                        select(count - 1)
                    else
                        return
                    event.accepted = true
                }
            }

            // A single click does nothing. A double-click sets the wallpaper and a right-click opens the menu.
            MouseArea {
                anchors.fill: carousel
                acceptedButtons: Qt.LeftButton | Qt.RightButton

                onDoubleClicked: mouse => {
                    const index = carousel.indexAt(mouse.x, mouse.y)
                    if (mouse.button === Qt.LeftButton && index >= 0)
                        window.apply(library.images[index].path, -1)
                }
                onClicked: mouse => {
                    const index = carousel.indexAt(mouse.x, mouse.y)
                    if (mouse.button !== Qt.RightButton || index < 0)
                        return
                    // Don't move the thumbnail to the center here, because opening the window of the menu would make
                    // the animation stutter
                    window.openMenu(library.images[index].path, carousel.mapToGlobal(mouse.x, mouse.y))
                }
                onWheel: wheel => {
                    const delta = wheel.angleDelta.y || wheel.angleDelta.x
                    if (delta !== 0)
                        carousel.move(delta > 0 ? -1 : 1, true)
                }
            }

            Text {
                anchors.centerIn: parent
                visible: carousel.count === 0
                text: library.scanning ? qsTr("Looking for wallpapers...") : qsTr("No wallpapers found")
                color: wallpapers.settings.galleryTextColor
                font: wallpapers.settings.popupFont
            }
        }

        Component {
            id: menuComponent

            // The menu has its own window, like the other menus of the bar. The window of a Qt popup would be resized
            // during the opening animation.
            Window {
                id: menuHost

                required property string path
                required property int screens
                required property point position
                required property rect area
                // True if a menu item was used or the menu was closed with Escape, and not by a click elsewhere
                property bool done: false

                flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.NoDropShadowWindowHint
                color: "transparent"
                width: menu.width
                height: menu.implicitHeight
                // Opens at the mouse cursor and stays inside the screen
                x: Math.round(Math.max(area.x, Math.min(position.x, area.x + area.width - width)))
                y: Math.round(Math.max(area.y, Math.min(position.y, area.y + area.height - height)))

                Component.onCompleted: {
                    if (screens > 1) {
                        // Set the menu as the parent, so that the garbage collector doesn't delete the items while it
                        // is open
                        menu.addItem(separatorComponent.createObject(menu.contentItem))
                        for (let index = 0; index < screens; index++)
                            menu.addItem(screenItemComponent.createObject(menu.contentItem, { index: index }))
                    }
                    // Update the layout before the window is shown, otherwise its size changes while it is visible
                    (menu.contentItem as ListView)?.forceLayout()
                    show()
                    requestActivate()
                    menu.open()
                }
                onActiveChanged: {
                    if (!active)
                        close()
                }
                onVisibleChanged: {
                    if (visible)
                        return
                    if (window.menu === menuHost)
                        window.menu = null
                    // A click elsewhere also closes the gallery
                    if (!done && !window.active)
                        window.dismiss()
                    destroy()
                }

                Component {
                    id: separatorComponent

                    MenuSeparator {}
                }

                Component {
                    id: screenItemComponent

                    MenuItem {
                        required property int index

                        text: qsTr("Set on screen %1").arg(index + 1)
                        onTriggered: window.apply(menuHost.path, index)
                    }
                }

                // Uses the same style as the context menu of the bar
                Menu {
                    id: menu

                    font: wallpapers.settings.menuFont
                    // Only set the active and inactive colors, so that disabled controls keep the ones from the style
                    palette.active.text: wallpapers.settings.menuTextColor
                    palette.inactive.text: wallpapers.settings.menuTextColor
                    topInset: 0
                    leftInset: 0
                    rightInset: 0
                    bottomInset: 0
                    popupType: Popup.Item
                    // Fades in. The style would let the menu grow from a third of its height instead.
                    enter: Transition {
                        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: wallpapers.settings.menuOpenDuration; easing.type: Easing.OutCubic }
                    }
                    onClosed: {
                        // If a menu item was used or the menu was closed with Escape, give the focus back to the
                        // gallery
                        if (menuHost.active) {
                            menuHost.done = true
                            window.requestActivate()
                        }
                        menuHost.close()
                    }

                    background: Rectangle {
                        implicitWidth: wallpapers.settings.menuWidth
                        radius: wallpapers.settings.menuRadius
                        color: wallpapers.settings.menuColor
                        border.color: wallpapers.settings.menuBorderColor
                    }

                    MenuItem {
                        text: qsTr("Set on all screens")
                        onTriggered: window.apply(menuHost.path, -1)
                    }
                }
            }
        }
    }
}
