pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Themes

Item {
    id: taskbar

    component PreviewIcons: QtObject {
        property string close
    }

    component Settings: QtObject {
        required property Theme theme

        // Show one button per app with all of its windows, or one button per window
        property bool grouping: true
        // Show the number of windows on buttons of apps with at least two windows
        property bool showCount: true
        // Show the indicator for open windows at the edge of the buttons
        property bool showIndicator: true
        // Show the titles of windows: never, focused (only the active window) or always
        property string titles: "never"
        property int titleMaxWidth: 64
        property bool tooltip: true
        // Action for a middle-click: launch (opens a new window of the app), close (closes the window) or none
        property string middleClick: "launch"
        property bool animation: true
        property int animationDuration: 300
        // Size of the icons in pixels
        property int iconSize: 16
        // Only show windows on the same screen as the bar
        property bool onlyThisScreen: false
        // Hide cloaked windows, for example windows on other virtual desktops
        property bool onlyVisible: false
        // Hide windows that can't be minimized, for example some dialogs
        property bool strictFiltering: true
        // Hide windows with exactly this class, process or title, for example ["Notepad.exe"]
        property list<string> ignoreClasses: []
        property list<string> ignoreProcesses: []
        property list<string> ignoreTitles: []
        // Show live previews of the windows if the mouse stays on a button for previewDelay milliseconds
        property bool preview: true
        property int previewDelay: 400
        property int previewWidth: 240
        // Fade out all other windows while the mouse is on a preview, so that only this window is visible
        property bool peek: true
        // Hide the widget if there are no pinned apps and no open windows
        property bool hideWhenEmpty: false
        property int spacing: 4
        // Padding before and after the icon and title of a button. On a vertical bar: above and below the icon.
        property int buttonPadding: 8
        // Distance between the buttons and the top and bottom edges of the bar. On a vertical bar: the left and right
        // edges. This also determines the height of the buttons.
        property int buttonMargin: 2
        property int buttonRadius: 5

        // Colors and fonts. They default to the theme, and titles use the font of the bar. Properties set in font
        // override it.
        property color textColor: theme.colors.text
        // Background of hovered and pressed buttons and of the active window
        property color hoverColor: theme.colors.hover
        property color pressedColor: theme.colors.pressed
        property color selectedColor: theme.colors.selected
        property font font
        // Indicator of the active window and of a window that requests attention. The second color is also used for the
        // background of its button.
        property color indicatorColor: theme.colors.accent
        property color attentionColor: theme.colors.critical
        // The badge with the number of windows
        property color countColor: theme.colors.border
        property color countTextColor: Qt.alpha(theme.colors.text, 0.85)
        property font countFont
        countFont.pixelSize: 9
        // The context menu
        property int menuWidth: 260
        property font menuFont: theme.menu.font
        // Icons in the context menu use the icon font of the theme. Properties set here override it.
        property font menuIconFont
        menuIconFont.family: theme.bar.iconFont.family
        menuIconFont.weight: theme.bar.iconFont.weight
        menuIconFont.variableAxes: theme.bar.iconFont.variableAxes
        // Font for emoji that are shown instead of an icon in the menu
        property font emojiFont
        emojiFont.family: "Segoe UI Emoji"
        property color menuColor: theme.menu.background
        property color menuBorderColor: theme.menu.border
        property color menuTextColor: theme.colors.text
        property real menuRadius: theme.menu.radius
        // Duration of the menu's fade-in animation in milliseconds
        property int menuOpenDuration: theme.menu.openDuration
        // The previews. previewIconFont is used for the close button. When the button is hovered, it uses
        // previewCloseTextColor and previewCloseColor.
        property color previewColor: theme.bar.background
        property color previewTextColor: theme.colors.text
        property color previewSecondaryTextColor: theme.colors.textSecondary
        property color previewHoverColor: theme.colors.hover
        property color previewPressedColor: theme.colors.pressed
        property real previewRadius: theme.popup.radius
        property font previewFont
        previewFont.family: theme.bar.font.family
        previewFont.pixelSize: 12
        readonly property PreviewIcons previewIcons: PreviewIcons {
            close: "\ue8bb"
        }
        property font previewIconFont
        previewIconFont.family: theme.popup.iconFont.family
        previewIconFont.weight: theme.popup.iconFont.weight
        previewIconFont.variableAxes: theme.popup.iconFont.variableAxes
        previewIconFont.pixelSize: 10
        property color previewCloseColor: "#C42B1C"
        property color previewCloseTextColor: "#ffffff"
        property int previewOpenDuration: theme.popup.openDuration
        property int previewCloseDuration: theme.popup.closeDuration
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: taskbar.theme
    }

    readonly property bool dark: theme.dark
    readonly property string edge: bar.edge
    readonly property bool vertical: bar.vertical

    // The buttons in their order, each as {key, app, windows}. A button stands for an app if grouping is on, otherwise
    // for a window or for a pinned app without windows. Pinned apps come first. The others follow in the order set by
    // dragging, then in the order they were opened.
    readonly property var buttons: {
        const pinned = []
        const others = []
        for (const app of apps.apps) {
            const into = app.pinned ? pinned : others
            if (settings.grouping || app.windows.length === 0)
                into.push({ key: app.id, app: app, windows: app.windows })
            else
                for (const window of app.windows)
                    into.push({ key: `window:${window.hwnd}`, app: app, windows: [window] })
        }
        const rank = button => {
            const index = order.indexOf(button.key)
            return index === -1 ? order.length + others.indexOf(button) : index
        }
        return pinned.concat(others.slice().sort((a, b) => rank(a) - rank(b)))
    }
    readonly property var buttonsByKey: {
        const byKey = {}
        for (const button of buttons)
            byKey[button.key] = button
        return byKey
    }
    // The keys of the buttons that aren't pinned, in the order set by dragging them on this taskbar
    property var order: []
    // Disables animations until the first buttons are visible, so that they aren't all animated at the start
    property bool ready: false
    readonly property string mimeType: "application/x-yasb-taskbar-button"
    // The key of the button that is being dragged. The other buttons make space for it until it is dropped.
    property string draggedKey: ""

    // The keys of the buttons in their order, and the length of each button after its animations. All positions are
    // calculated from these values and not from the current sizes. Otherwise buttons could overlap while they are
    // resized and moved at the same time.
    property var placed: []
    property var lengths: ({})
    // The position of each button along the bar by key, and the total length
    readonly property var layout: {
        const at = {}
        let offset = 0
        for (const key of placed) {
            at[key] = offset
            const length = lengths[key] ?? 0
            // The spacing after a button shrinks together with it
            offset += length > 0 ? length + settings.spacing : 0
        }
        return { offsets: at, extent: Math.max(0, offset - settings.spacing) }
    }
    readonly property var offsets: layout.offsets
    readonly property real extent: layout.extent
    // The length of the widget follows the animations of the buttons, so that the items next to it also move smoothly
    property real shownExtent: extent
    Behavior on shownExtent {
        enabled: taskbar.settings.animation && taskbar.ready
        NumberAnimation { duration: taskbar.settings.animationDuration; easing.type: Easing.OutCubic }
    }
    // The buttons of closed apps that are still shrinking and fading out, with the time in milliseconds when this ends
    property var leaving: ({})

    function setLength(key: string, length: real) {
        if (lengths[key] === length)
            return
        const changed = Object.assign({}, lengths)
        changed[key] = length
        lengths = changed
    }

    // Updates the entries of a list model to match these keys. It moves and inserts entries instead of resetting the
    // model, so that delegates are kept.
    function syncModel(model: ListModel, keys: var) {
        const wanted = new Set(keys)
        for (let i = model.count - 1; i >= 0; i--) {
            if (!wanted.has(model.get(i).key))
                model.remove(i)
        }
        for (let i = 0; i < keys.length; i++) {
            const found = modelIndex(model, keys[i], i)
            if (found === -1)
                model.insert(i, { key: keys[i] })
            else if (found !== i)
                model.move(found, i, 1)
        }
    }

    function modelIndex(model: ListModel, key: string, from: int): int {
        for (let i = from; i < model.count; i++) {
            if (model.get(i).key === key)
                return i
        }
        return -1
    }

    function modelKeys(model: ListModel): var {
        const keys = []
        for (let i = 0; i < model.count; i++)
            keys.push(model.get(i).key)
        return keys
    }

    function sync() {
        if (draggedKey !== "")
            return
        // Use buttons directly, because buttonsByKey can still contain the old values here
        const live = buttons.map(button => button.key)
        const liveSet = new Set(live)
        const now = Date.now()
        const stillLeaving = {}
        for (const key of Object.keys(leaving)) {
            if (!liveSet.has(key) && leaving[key] > now)
                stillLeaving[key] = leaving[key]
        }
        // The button of a closed app keeps its position after the previous button while it shrinks
        const current = modelKeys(buttonModel)
        const after = {}
        current.forEach((key, i) => {
            if (liveSet.has(key))
                return
            if (!(key in stillLeaving)) {
                if (!(key in leaving) && settings.animation && ready)
                    stillLeaving[key] = now + settings.animationDuration
                else
                    return
            }
            let before = ""
            for (let j = i - 1; j >= 0; j--) {
                if (liveSet.has(current[j])) {
                    before = current[j]
                    break
                }
            }
            after[key] = before
        })
        leaving = stillLeaving
        const keys = []
        const placeLeaving = before => {
            for (const key of Object.keys(after)) {
                if (after[key] === before)
                    keys.push(key)
            }
        }
        placeLeaving("")
        for (const key of live) {
            keys.push(key)
            placeLeaving(key)
        }
        syncModel(buttonModel, keys)
        placed = keys
        const soonest = Math.min(...Object.values(stillLeaving))
        if (Number.isFinite(soonest)) {
            leaveTimer.interval = Math.max(1, soonest - now)
            leaveTimer.restart()
        }
        const kept = {}
        for (const key of keys) {
            if (key in lengths)
                kept[key] = lengths[key]
        }
        lengths = kept
    }

    // Returns the key of the button at this position. Buttons that are being removed are ignored.
    function keyAt(x: real, y: real): string {
        const along = vertical ? y : x
        for (const key of placed) {
            const start = offsets[key]
            const length = lengths[key] ?? 0
            if (length > 0 && along >= start && along < start + length + settings.spacing)
                return key
        }
        return ""
    }

    // Moves the dragged button to the position of the button under the mouse
    function dragTo(x: real, y: real) {
        const over = keyAt(x, y)
        const from = modelIndex(buttonModel, draggedKey, 0)
        const to = modelIndex(buttonModel, over, 0)
        if (over !== "" && from !== -1 && to !== -1 && to !== from) {
            buttonModel.move(from, to, 1)
            placed = modelKeys(buttonModel)
        }
    }

    // Saves the new position of the dragged button. A pinned app is moved within the pinned ones. Another app is pinned
    // if it was dropped before the last pinned app. Otherwise its position on this taskbar is saved.
    function drop() {
        const entry = buttonsByKey[draggedKey]
        if (!entry)
            return
        const keys = modelKeys(buttonModel)
        const index = keys.indexOf(draggedKey)
        let lastPinned = -1
        const pinnedBefore = new Set()
        keys.forEach((key, i) => {
            const other = buttonsByKey[key]
            if (key === draggedKey || !other?.app.pinned || other.app.id === entry.app.id)
                return
            lastPinned = i
            if (i < index)
                pinnedBefore.add(other.app.id)
        })
        if (entry.app.pinned)
            apps.move(entry.app.id, pinnedBefore.size)
        else if (index < lastPinned)
            apps.pin(entry.app.id, pinnedBefore.size)
        else
            order = keys.filter(key => !(buttonsByKey[key]?.app.pinned ?? true))
    }

    function endDrag() {
        draggedKey = ""
        sync()
    }

    onButtonsChanged: sync()
    Component.onCompleted: {
        sync()
        ready = true
    }
    Component.onDestruction: previewPopup.dismiss()

    // A hidden widget must not use space on the bar, because the slot reserves the implicit size
    readonly property bool shown: !settings.hideWhenEmpty || buttons.length > 0

    implicitWidth: !shown ? 0 : vertical ? bar.width : shownExtent
    implicitHeight: !shown ? 0 : vertical ? shownExtent : settings.iconSize + 12

    // Removes the buttons of closed apps after their animation
    Timer {
        id: leaveTimer

        onTriggered: taskbar.sync()
    }
    visible: shown

    TaskbarApps {
        id: apps

        screenName: taskbar.settings.onlyThisScreen ? taskbar.bar.screenName : ""
        onlyVisible: taskbar.settings.onlyVisible
        strictFiltering: taskbar.settings.strictFiltering
        ignoreClasses: taskbar.settings.ignoreClasses
        ignoreProcesses: taskbar.settings.ignoreProcesses
        ignoreTitles: taskbar.settings.ignoreTitles
        onJumpListRead: (appId, jumpList) => {
            const button = taskbar.menuButton
            taskbar.menuButton = null
            if (button?.app?.id === appId)
                taskbar.openMenu(button, jumpList)
        }
    }

    ListModel {
        id: buttonModel
    }

    // Creates the context menu: first the entries of the app itself, then starting, pinning and closing it. Every entry
    // is {type, text, icon, iconText, glyph, iconSize, action, target, arguments}. type is item, label (can't be
    // selected) or separator.
    function menuEntries(button: Item, offered: var): var {
        const app = button.app
        const entries = []
        const glyphs = {
            window: "\ue78b", private: "\ue727", profile: "\ue756", folder: "\ue8b7", explorer: "\ue8b7"
        }
        const bin = offered.items.find(item => item.kind === "recycleBin")
        if (bin) {
            if (bin.items > 0) {
                entries.push({ type: "label", text: qsTr("%n item(s), %1", "", bin.items)
                    .arg(Qt.locale().formattedDataSize(bin.bytes)) })
                entries.push({ type: "item", glyph: "\ue74d", text: qsTr("Empty Recycle Bin"), action: "emptyBin" })
            }
        } else {
            const folders = offered.items.filter(item => item.kind === "folder")
            if (folders.length > 0)
                entries.push({ type: "label", text: qsTr("Pinned") })
            for (const item of folders.concat(offered.items.filter(item => item.kind !== "folder")))
                entries.push({ type: "item", text: item.text, action: "launch", target: item.target,
                    arguments: item.arguments, glyph: glyphs[item.kind], icon: item.icon, iconText: item.iconText })
        }
        if (entries.length > 0)
            entries.push({ type: "separator" })
        // If an app is only known by its window, it can't be started or pinned
        const known = !app.id.startsWith("window:")
        if (known)
            entries.push({ type: "item", icon: button.icon, text: offered.name || button.window?.title || app.name,
                action: "launch", target: app.id, arguments: "" })
        if (app.pinned)
            entries.push({ type: "item", glyph: "\ue77a", text: qsTr("Unpin from taskbar"), action: "unpin" })
        else if (known)
            entries.push({ type: "item", glyph: "\ue718", text: qsTr("Pin to taskbar"), action: "pin" })
        if (button.running) {
            entries.push({ type: "separator" })
            entries.push({ type: "item", glyph: "\ue8bb", iconSize: 11, action: "close",
                text: button.windows.length > 1 ? qsTr("Close all %1 windows").arg(button.windows.length)
                    : qsTr("Close window") })
        }
        return entries
    }

    function runEntry(entry: var, button: var) {
        switch (entry.action) {
        case "launch":
            apps.launch(entry.target, entry.arguments)
            break
        case "emptyBin":
            apps.emptyRecycleBin()
            break
        case "pin":
            apps.pin(button.app.id)
            break
        case "unpin":
            apps.unpin(button.app.id)
            break
        case "close":
            for (const window of button.windows)
                apps.close(window.hwnd)
            break
        }
    }

    // The button that was right-clicked. Its menu opens when jumpListRead is emitted.
    property Item menuButton: null

    function askForMenu(button: Item) {
        menuButton = button
        apps.readJumpList(button.app.id)
    }

    function openMenu(button: Item, offered: var) {
        menu?.close()
        const start = button.mapToGlobal(0, 0)
        const screen = taskbar.Screen
        menu = menuComponent.createObject(null, {
            entries: menuEntries(button, offered),
            button: { app: button.app, windows: button.windows },
            anchor: Qt.rect(start.x, start.y, button.width, button.height),
            // Use the size of this screen, because desktopAvailableHeight includes all screens
            area: Qt.rect(screen.virtualX, screen.virtualY, screen.width, screen.height)
        })
    }

    // The open menu, or null
    property Window menu: null

    Component {
        id: menuComponent

        // The menu has its own window, like the other menus of the bar. Qt would keep a popup inside the work area and
        // show it below the bar.
        Window {
            id: menuHost

            required property var entries
            // The app and windows for this menu. They don't change while the menu is open.
            required property var button
            required property rect anchor
            required property rect area
            readonly property int gap: 6
            readonly property int iconSize: 16

            flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.NoDropShadowWindowHint
            color: "transparent"
            width: menu.width
            height: menu.implicitHeight
            // Next to the button, away from the edge of the bar and inside the screen
            x: {
                const wanted = taskbar.edge === "left" ? anchor.x + anchor.width + gap
                    : taskbar.edge === "right" ? anchor.x - width - gap : anchor.x + (anchor.width - width) / 2
                return Math.round(Math.max(area.x, Math.min(wanted, area.x + area.width - width)))
            }
            y: {
                const wanted = taskbar.edge === "bottom" ? anchor.y - height - gap
                    : taskbar.edge === "top" ? anchor.y + anchor.height + gap : anchor.y
                return Math.round(Math.max(area.y, Math.min(wanted, area.y + area.height - height)))
            }

            Component.onCompleted: {
                for (const entry of entries) {
                    // Set the menu as the parent. Without a parent, the JavaScript garbage collector can delete the
                    // items while the menu is open.
                    const item = entry.type === "separator" ? separatorComponent.createObject(menu.contentItem)
                        : itemComponent.createObject(menu.contentItem, { entry: entry })
                    menu.addItem(item)
                }
                // Update the layout before the window is shown, otherwise it opens with the old size
                menu.contentItem.forceLayout?.()
                show()
                requestActivate()
                menu.open()
            }
            onActiveChanged: {
                if (!active)
                    close()
            }
            onVisibleChanged: {
                if (!visible) {
                    if (taskbar.menu === menuHost)
                        taskbar.menu = null
                    destroy()
                }
            }

            Component {
                id: itemComponent

                MenuItem {
                    id: menuItem

                    required property var entry
                    readonly property int iconSize: entry.iconSize ?? menuHost.iconSize

                    text: entry.text
                    enabled: entry.type === "item"

                    contentItem: RowLayout {
                        spacing: 8
                        layoutDirection: menuItem.mirrored ? Qt.RightToLeft : Qt.LeftToRight

                        Item {
                            visible: menuItem.enabled
                            Layout.preferredWidth: menuHost.iconSize
                            Layout.preferredHeight: menuHost.iconSize

                            Image {
                                id: image

                                anchors.centerIn: parent
                                width: menuItem.iconSize
                                height: menuItem.iconSize
                                // The icon is requested again with every new revision, so that it appears when it has
                                // finished loading
                                source: (menuItem.entry.icon ?? "").startsWith("image://icon/")
                                    ? menuItem.entry.icon.replace(/\/\d+$/, "/" + apps.iconRevision)
                                    : (menuItem.entry.icon ?? "")
                                sourceSize: Qt.size(menuItem.iconSize, menuItem.iconSize)
                                asynchronous: menuItem.entry.icon?.startsWith("file:") ?? false
                                fillMode: Image.PreserveAspectFit
                            }

                            Text {
                                anchors.centerIn: parent
                                visible: image.status !== Image.Ready
                                text: menuItem.entry.iconText ?? menuItem.entry.glyph ?? ""
                                textFormat: Text.PlainText
                                font.family: menuItem.entry.iconText ? taskbar.settings.emojiFont.family : taskbar.settings.menuIconFont.family
                                font.weight: menuItem.entry.iconText ? taskbar.settings.emojiFont.weight : taskbar.settings.menuIconFont.weight
                                font.variableAxes: menuItem.entry.iconText ? taskbar.settings.emojiFont.variableAxes : taskbar.settings.menuIconFont.variableAxes
                                font.pixelSize: menuItem.iconSize
                                color: menuItem.palette.text
                                Accessible.ignored: true
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: menuItem.text
                            textFormat: Text.PlainText
                            font: menuItem.font
                            color: menuItem.palette.text
                            elide: Text.ElideRight
                            Accessible.ignored: true
                        }
                    }

                    // Delay the action, because it can process window events while the menu is still closing
                    onTriggered: Qt.callLater(taskbar.runEntry, entry, menuHost.button)
                }
            }

            Component {
                id: separatorComponent

                MenuSeparator {}
            }

            // Uses the same style as the context menu of the bar
            Menu {
                id: menu

                font: taskbar.settings.menuFont
                topInset: 0
                leftInset: 0
                rightInset: 0
                bottomInset: 0
                popupType: Popup.Item
                // Fades in. The style would let the menu grow from a third of its height instead.
                enter: Transition {
                    NumberAnimation { property: "opacity"; from: 0; to: 1; duration: taskbar.settings.menuOpenDuration; easing.type: Easing.OutCubic }
                }
                // The text color of the menu items. Only set the active and inactive colors, so that disabled controls
                // keep the ones from the style.
                palette.active.text: taskbar.settings.menuTextColor
                palette.active.windowText: taskbar.settings.menuTextColor
                palette.active.buttonText: taskbar.settings.menuTextColor
                palette.inactive.text: taskbar.settings.menuTextColor
                palette.inactive.windowText: taskbar.settings.menuTextColor
                palette.inactive.buttonText: taskbar.settings.menuTextColor
                onClosed: menuHost.close()

                background: Rectangle {
                    implicitWidth: taskbar.settings.menuWidth
                    radius: taskbar.settings.menuRadius
                    color: taskbar.settings.menuColor
                    border.color: taskbar.settings.menuBorderColor
                }
            }
        }
    }

    TaskbarPreview {
        id: previewPopup

        host: taskbar
        backend: apps
        buttonsByKey: taskbar.buttonsByKey
        syncModel: taskbar.syncModel
        allowed: taskbar.settings.preview && taskbar.draggedKey === "" && taskbar.menu === null
        peek: taskbar.settings.peek
        previewDelay: taskbar.settings.previewDelay
        previewWidth: taskbar.settings.previewWidth
        animation: taskbar.settings.animation
        animationDuration: taskbar.settings.animationDuration
        edge: taskbar.edge
        vertical: taskbar.vertical
        hoveredRunning: (previewPopup.hovered as AppButton)?.running ?? false
        pendingRunning: (previewPopup.previewPending as AppButton)?.running ?? false
        pendingKey: (previewPopup.previewPending as AppButton)?.key ?? ""
        tint: taskbar.settings.previewColor
        textColor: taskbar.settings.previewTextColor
        secondaryTextColor: taskbar.settings.previewSecondaryTextColor
        hoverColor: taskbar.settings.previewHoverColor
        pressedColor: taskbar.settings.previewPressedColor
        radius: taskbar.settings.previewRadius
        titleFont: taskbar.settings.previewFont
        iconFont: taskbar.settings.previewIconFont
        closeIcon: taskbar.settings.previewIcons.close
        closeColor: taskbar.settings.previewCloseColor
        closeTextColor: taskbar.settings.previewCloseTextColor
        attentionColor: taskbar.settings.attentionColor
        openDuration: taskbar.settings.previewOpenDuration
        closeDuration: taskbar.settings.previewCloseDuration
    }

    // Handles dragging the buttons of this taskbar. If a file is held over a button, its window is activated, so that
    // the file can be dropped there.
    DropArea {
        id: dropArea

        // The key of the button below a dragged file
        property string fileOver: ""

        anchors.fill: strip
        onEntered: drag => {
            const key = drag.formats.includes(taskbar.mimeType) ? drag.getDataAsString(taskbar.mimeType) : ""
            if (key !== "" && !(key in taskbar.buttonsByKey))
                drag.accepted = false
        }
        onPositionChanged: drag => {
            if (taskbar.draggedKey !== "") {
                taskbar.dragTo(drag.x, drag.y)
                return
            }
            const key = taskbar.keyAt(drag.x, drag.y)
            if (key !== fileOver) {
                fileOver = key
                fileTimer.restart()
            }
        }
        onExited: {
            fileOver = ""
            fileTimer.stop()
        }
        onDropped: drop => {
            fileOver = ""
            fileTimer.stop()
            if (taskbar.draggedKey === "") {
                drop.accepted = false
                return
            }
            taskbar.drop()
            drop.accept(Qt.MoveAction)
            taskbar.endDrag()
        }

        Timer {
            id: fileTimer

            interval: 600
            onTriggered: {
                const windows = taskbar.buttonsByKey[dropArea.fileOver]?.windows ?? []
                const window = windows.find(window => window.active) ?? windows[0]
                if (window)
                    apps.focus(window.hwnd)
            }
        }
    }

    // The buttons. Their positions depend on the lengths of the buttons before them.
    Item {
        id: strip

        objectName: "buttons"
        // The number of buttons without those that are being removed
        readonly property int count: taskbar.buttons.length

        width: taskbar.vertical ? taskbar.width : taskbar.extent
        height: taskbar.vertical ? taskbar.extent : taskbar.height

        Repeater {
            model: buttonModel

            component AppButton: Item {
                id: button

                required property string key
                readonly property var current: taskbar.buttonsByKey[key] ?? null
                // The last data of the button, used while it is being removed after its app was closed
                property var kept: null
                readonly property var entry: current ?? kept
                readonly property bool leaving: key in taskbar.leaving
                readonly property var app: entry?.app ?? null
                readonly property var windows: entry?.windows ?? []
                readonly property bool running: windows.length > 0
                readonly property var activeWindow: windows.find(window => window.active) ?? null
                readonly property bool active: activeWindow !== null && !activeWindow.minimized
                readonly property bool flashing: windows.some(window => window.flashing)
                readonly property bool minimized: running && windows.every(window => window.minimized)
                // The window used for the title and for clicks: the active window or the first one
                readonly property var window: activeWindow ?? windows[0] ?? null
                readonly property bool titled: !taskbar.vertical && running
                    && (taskbar.settings.titles === "always" || (taskbar.settings.titles === "focused" && active))
                readonly property string icon: app?.pinned || !window ? (app?.icon ?? "") : window.icon
                // The length of the button after the animation of its title
                readonly property real length: leaving ? 0 : taskbar.settings.iconSize + 2 * taskbar.settings.buttonPadding
                    + (titled ? title.width + 6 : 0)
                // Animates new buttons, except for the first ones after the start
                property real shown: 1
                // The first position is set without an animation
                property bool placedOnce: false

                // Activates the window, switches between the windows of a group or starts a pinned app
                function click() {
                    if (!running) {
                        apps.launch(app.id)
                        return
                    }
                    if (windows.length === 1) {
                        apps.activate(windows[0].hwnd)
                        return
                    }
                    const index = windows.findIndex(window => window.active)
                    apps.activate(windows[(index + 1) % windows.length].hwnd)
                }

                // Only animate the position after it was set for the first time
                function place() {
                    placedOnce = true
                }

                onCurrentChanged: {
                    if (current)
                        kept = current
                }
                onLeavingChanged: {
                    if (leaving) {
                        appear.stop()
                        fade.start()
                    } else {
                        fade.stop()
                        shown = 1
                    }
                }
                onLengthChanged: taskbar.setLength(key, length)
                Component.onCompleted: {
                    kept = current
                    taskbar.setLength(key, length)
                    if (taskbar.settings.animation && taskbar.ready) {
                        shown = 0
                        appear.start()
                    }
                    // Unlike a timer, Qt.callLater does nothing if the button has been destroyed in the meantime
                    Qt.callLater(button.place)
                }

                // The animated position and length along the bar. x, y, width and height are calculated from them for
                // horizontal and vertical bars.
                property real along: taskbar.offsets[key] ?? 0
                property real size: length
                x: taskbar.vertical ? 0 : along
                y: taskbar.vertical ? along : 0
                width: taskbar.vertical ? strip.width : size
                height: taskbar.vertical ? size : strip.height
                enabled: !leaving
                clip: true
                Accessible.role: Accessible.Button
                Accessible.name: window?.title ?? app?.name ?? ""
                Accessible.onPressAction: click()
                // The dragged button is dimmed at the position where it would be dropped
                opacity: (taskbar.draggedKey === key ? 0.3 : 1) * shown
                scale: 0.5 + shown / 2

                Behavior on along {
                    enabled: taskbar.settings.animation && button.placedOnce
                    NumberAnimation { duration: taskbar.settings.animationDuration; easing.type: Easing.OutCubic }
                }
                Behavior on size {
                    enabled: taskbar.settings.animation && button.placedOnce
                    NumberAnimation { duration: taskbar.settings.animationDuration; easing.type: Easing.OutCubic }
                }

                NumberAnimation {
                    id: fade

                    target: button
                    property: "shown"
                    to: 0
                    duration: taskbar.settings.animationDuration
                    easing.type: Easing.OutCubic
                }

                NumberAnimation {
                    id: appear

                    target: button
                    property: "shown"
                    to: 1
                    duration: taskbar.settings.animationDuration
                    easing.type: Easing.OutCubic
                }

                Drag.active: dragHandler.active
                Drag.dragType: Drag.Automatic
                Drag.supportedActions: Qt.MoveAction
                Drag.mimeData: ({ [taskbar.mimeType]: button.key })
                Drag.imageSource: button.icon
                Drag.imageSourceSize: Qt.size(taskbar.settings.iconSize, taskbar.settings.iconSize)
                Drag.hotSpot: Qt.point(taskbar.settings.iconSize / 2, taskbar.settings.iconSize / 2)
                Drag.onDragStarted: {
                    previewPopup.dismiss()
                    taskbar.draggedKey = button.key
                }
                Drag.onDragFinished: taskbar.endDrag()

                Rectangle {
                    anchors.fill: parent
                    anchors.topMargin: taskbar.vertical ? 0 : taskbar.settings.buttonMargin
                    anchors.bottomMargin: taskbar.vertical ? 0 : taskbar.settings.buttonMargin
                    anchors.leftMargin: taskbar.vertical ? taskbar.settings.buttonMargin : 0
                    anchors.rightMargin: taskbar.vertical ? taskbar.settings.buttonMargin : 0
                    radius: taskbar.settings.buttonRadius
                    color: button.flashing ? "transparent"
                        : tap.pressed ? taskbar.settings.pressedColor
                        : button.active ? taskbar.settings.selectedColor
                        : hover.hovered && taskbar.draggedKey === "" ? taskbar.settings.hoverColor : "transparent"

                    Behavior on color {
                        enabled: taskbar.settings.animation
                        ColorAnimation { duration: 120 }
                    }

                    Rectangle {
                        id: attentionHighlight

                        anchors.fill: parent
                        radius: taskbar.settings.buttonRadius
                        visible: button.flashing
                        color: Qt.alpha(taskbar.settings.attentionColor, 0.28)

                        SequentialAnimation on opacity {
                            running: button.flashing && !button.leaving
                                && taskbar.settings.animation && taskbar.settings.animationDuration > 0
                            NumberAnimation { from: 0; to: 1; duration: 500; easing.type: Easing.InOutSine }
                            SequentialAnimation {
                                loops: 5
                                PauseAnimation { duration: 500 }
                                NumberAnimation { from: 1; to: 0; duration: 800; easing.type: Easing.InOutSine }
                                PauseAnimation { duration: 200 }
                                NumberAnimation { from: 0; to: 1; duration: 200; easing.type: Easing.InOutSine }
                            }
                            onStopped: attentionHighlight.opacity = 1
                        }
                    }
                }

                // The icon stays at the start of the button. The title becomes visible when the button gets wider.
                Image {
                    x: taskbar.vertical ? (parent.width - width) / 2 : taskbar.settings.buttonPadding
                    y: (parent.height - height) / 2
                    source: button.icon
                    width: taskbar.settings.iconSize
                    height: taskbar.settings.iconSize
                    sourceSize: Qt.size(taskbar.settings.iconSize, taskbar.settings.iconSize)
                }

                Label {
                    id: title

                    objectName: "title"
                    x: taskbar.settings.buttonPadding + taskbar.settings.iconSize + 6
                    y: (parent.height - height) / 2
                    visible: !taskbar.vertical && taskbar.settings.titles !== "never"
                    width: Math.min(implicitWidth, taskbar.settings.titleMaxWidth)
                    text: button.window?.title ?? ""
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    color: taskbar.settings.textColor
                    font: taskbar.settings.font
                    opacity: button.titled ? (button.minimized ? 0.6 : 1) : 0

                    Behavior on opacity {
                        enabled: taskbar.settings.animation && button.placedOnce
                        NumberAnimation { duration: taskbar.settings.animationDuration; easing.type: Easing.OutCubic }
                    }
                }

                // The indicator at the edge of the button. It is short for open windows, and long for the active window
                // or one that requests attention.
                Rectangle {
                    objectName: "indicator"
                    readonly property real length: button.active || button.flashing ? 16 : 6

                    visible: taskbar.settings.showIndicator && button.running
                    x: taskbar.edge === "left" ? taskbar.settings.buttonMargin
                        : taskbar.edge === "right" ? parent.width - width - taskbar.settings.buttonMargin
                        : (parent.width - width) / 2
                    y: taskbar.vertical ? (parent.height - height) / 2 : parent.height - height - taskbar.settings.buttonMargin
                    width: taskbar.vertical ? 3 : length
                    height: taskbar.vertical ? length : 3
                    radius: 1.5
                    color: button.flashing ? taskbar.settings.attentionColor : button.active ? taskbar.settings.indicatorColor
                        : Qt.alpha(taskbar.settings.textColor, button.minimized ? 0.35 : 0.55)

                    Behavior on width {
                        enabled: taskbar.settings.animation
                        NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
                    }
                    Behavior on height {
                        enabled: taskbar.settings.animation
                        NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
                    }
                }

                // The number of windows of a grouped button
                Rectangle {
                    objectName: "count"
                    visible: taskbar.settings.grouping && taskbar.settings.showCount && button.windows.length > 1
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 3
                    width: Math.max(height, countText.implicitWidth + 4)
                    height: 11
                    radius: 5.5
                    color: taskbar.settings.countColor

                    Text {
                        id: countText

                        anchors.centerIn: parent
                        text: String(button.windows.length)
                        textFormat: Text.PlainText
                        color: taskbar.settings.countTextColor
                        font: taskbar.settings.countFont
                    }
                }

                HoverHandler {
                    id: hover

                    onHoveredChanged: previewPopup.hoverButton(button, hovered)
                }

                TapHandler {
                    id: tap

                    acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                    onTapped: (point, mouseButton) => {
                        previewPopup.pressButton(button)
                        if (mouseButton === Qt.LeftButton)
                            button.click()
                        else if (mouseButton === Qt.RightButton)
                            taskbar.askForMenu(button)
                        else if (taskbar.settings.middleClick === "launch")
                            apps.launch(button.app.id)
                        else if (taskbar.settings.middleClick === "close" && button.window)
                            apps.close(button.window.hwnd)
                    }
                }

                DragHandler {
                    id: dragHandler

                    target: null
                    acceptedButtons: Qt.LeftButton
                }

                ToolTip {
                    popupType: Popup.Window
                    visible: taskbar.settings.tooltip && hover.hovered && taskbar.draggedKey === "" && taskbar.menu === null
                        && !(taskbar.settings.preview && button.running)
                    delay: 500
                    text: button.running ? button.windows.map(window => window.title).join("\n")
                        : (button.app?.name ?? "")
                    // On the side facing away from the screen edge
                    x: taskbar.edge === "left" ? button.width + 6 : taskbar.edge === "right" ? -implicitWidth - 6 : (button.width - implicitWidth) / 2
                    y: taskbar.bar.vertical ? (button.height - implicitHeight) / 2 : taskbar.edge === "bottom" ? -implicitHeight - 6 : button.height + 6
                }
            }

            delegate: AppButton {}
        }
    }
}
