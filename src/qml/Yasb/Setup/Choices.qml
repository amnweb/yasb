import QtQuick

// The options the user can change during the setup, with their defaults
QtObject {
    id: choices

    property bool backdropSupported: false
    // The built-in widgets by name, with title and description
    property var manifests: ({})

    // top or bottom. The widgets don't support vertical bars yet.
    property string edge: "top"
    // bar, floating or islands
    property string barStyle: "bar"
    property int thickness: 40
    // * or primary
    property string screens: "*"
    property bool backdrop: backdropSupported
    property bool alwaysOnTop: true
    // Only used if alwaysOnTop is on
    property bool hideOnFullscreen: false
    // never, always or maximized
    property string autoHide: "never"
    // Only used if autoHide is never
    property bool reserveSpace: true
    property bool updateCheck: true
    property bool autostart: false

    // name, icon and the default side, if there is one
    readonly property var offered: [
        ["KomorebiWorkspaces", "\uECA5"],
        ["GlazewmWorkspaces", "\uECA5"],
        ["WindowsDesktops", "\uE7C4"],
        ["Taskbar", "\uE90E"],
        ["ActiveWindow", "\uECAA", "left"],
        ["Clock", "\uEC92", "center"],
        ["Weather", "\uE753"],
        ["Media", "\uE8D6", "right"],
        ["AudioVisualizer", "\uE9E9"],
        ["Cpu", "\uEEA1"],
        ["Memory", "\uEEA0"],
        ["Gpu", "\uF211"],
        ["Disk", "\uEDA2"],
        ["NetworkTraffic", "\uEDA3"],
        ["Systray", "\uE70E", "right"],
        ["Language", "\uE765"],
        ["Bluetooth", "\uE702"],
        ["Logitech", "\uE962"],
        ["Network", "\uE701", "right"],
        ["Volume", "\uE767", "right"],
        ["Microphone", "\uE720"],
        ["Brightness", "\uE706"],
        ["Battery", "\ueba6"],
        ["PowerPlan", "\uE945"],
        ["Updates", "\uE896"],
        ["Github", "\uE943"],
        ["ServerMonitor", "\uf760"],
        ["Obs", "\uE7C8"],
        ["Wallpapers", "\uE91B"],
        ["WindowSwitcher", "\uf156"],
        ["Launchpad", "\ue8a9"],
        ["QuickLaunch", "\uE721"],
        ["Bin", "\uE74D"],
        ["Dnd", "\uE708"],
        ["Notifications", "\uE7E7", "right"],
        ["PowerMenu", "\uE7E8", "right"]
    ]

    // A list with a header row for every position, followed by its widgets
    readonly property ListModel widgets: ListModel {}

    function chosenWidgets(): var {
        const chosen = { left: [], center: [], right: [] }
        let position = "left"
        for (let index = 0; index < widgets.count; index++) {
            const row = widgets.get(index)
            if (row.header)
                position = row.name
            else
                chosen[position].push(row.name)
        }
        return chosen
    }

    // The widgets that aren't on the bar yet
    function available(): var {
        const shown = new Set()
        for (let index = 0; index < widgets.count; index++)
            shown.add(widgets.get(index).name)
        return offered.filter(widget => !shown.has(widget[0])).map(widget => widgetRow(widget))
    }

    function addWidget(position: string, name: string): void {
        let index = 0
        while (!(widgets.get(index).header && widgets.get(index).name === position))
            index++
        index++
        while (index < widgets.count && !widgets.get(index).header)
            index++
        widgets.insert(index, widgetRow(offered.find(widget => widget[0] === name)))
    }

    // Widgets can't be moved above the first header
    function moveWidget(from: int, to: int): void {
        if (to >= 1 && to < widgets.count && to !== from)
            widgets.move(from, to, 1)
    }

    function widgetRow(widget: var): var {
        const manifest = manifests[widget[0]]
        return { header: false, name: widget[0], title: manifest.title, description: manifest.description, icon: widget[1] }
    }

    function toSetup(): var {
        return {
            edge: edge,
            style: barStyle,
            thickness: thickness,
            screens: screens,
            backdrop: backdrop,
            alwaysOnTop: alwaysOnTop,
            hideOnFullscreen: alwaysOnTop && hideOnFullscreen,
            autoHide: autoHide,
            reserveSpace: autoHide === "never" && reserveSpace,
            widgets: chosenWidgets(),
            updateCheck: updateCheck,
            autostart: autostart
        }
    }

    Component.onCompleted: {
        const positions = [["left", qsTr("Left")], ["center", qsTr("Center")], ["right", qsTr("Right")]]
        for (const [position, heading] of positions) {
            widgets.append({ header: true, name: position, title: heading, description: "", icon: "" })
            for (const widget of offered) {
                if (widget[2] === position)
                    widgets.append(widgetRow(widget))
            }
        }
    }
}
