import QtQuick
import Yasb
import Yasb.AppWindow

// What the window shows, and the colours its pages share
QtObject {
    id: state

    required property Addons addons
    // all, widget, theme, layout, config, help, or installed
    property string section: "all"
    // The addon the detail page shows, or null
    property var shown: null
    property string query
    property real pageMargin
    readonly property int columnGap: 16
    readonly property int rowGap: 32
    readonly property int cardHeight: 220
    readonly property bool searching: query.trim() !== ""
    property var past: []
    property var here: null
    readonly property bool canGoBack: past.length > 0

    onSectionChanged: Qt.callLater(record)
    onShownChanged: Qt.callLater(record)
    onSearchingChanged: Qt.callLater(record)
    Component.onCompleted: here = { section: section, shown: shown }

    // Windows' curve for something that moves from one place to another
    readonly property list<real> glide: [0.55, 0.55, 0, 1, 1, 1]
    readonly property color divider: Colors.dark ? Qt.alpha("#ffffff", 0.0837) : Qt.alpha("#000000", 0.0803)
    readonly property color cautionBackground: Colors.dark ? "#433519" : "#fff4ce"

    signal actRequested(var addon)
    signal updateAllRequested
    signal linkRequested
    signal mouseMoved(Item card, point position)

    function installedRow(id: string): var {
        return addons.installed.find(row => row.id === id) ?? null
    }

    // install, update or installed
    function action(addon: var): string {
        const row = installedRow(addon.id)
        return row === null ? "install" : row.update > 0 ? "update" : "installed"
    }

    // Whether an install or update of this type can start now: a config waits for all others, and they for it
    function canStart(type: string): bool {
        return type === "config" ? addons.busy.length === 0 : !addons.configBusy
    }

    function record() {
        if (section === "all" && shown === null && !searching) {
            past = []
            here = { section: section, shown: shown }
            return
        }
        if (here.section === section && (here.shown?.id ?? "") === (shown?.id ?? ""))
            return
        past = [...past, here]
        here = { section: section, shown: shown }
    }

    function back() {
        if (past.length === 0)
            return
        here = past[past.length - 1]
        past = past.slice(0, -1)
        section = here.section
        shown = here.shown
    }

    function showSection(name: string) {
        section = name
        shown = null
    }

    // 2026-11-22 as 22 Nov 2026
    function date(text: string): string {
        const parsed = new Date(`${text}T00:00:00`)
        return isNaN(parsed) ? text : Qt.formatDate(parsed, "d MMM yyyy")
    }

    // Cards at least 160 wide
    function columns(width: real): int {
        return Math.max(1, Math.min(8, Math.floor(width / (160 + columnGap))))
    }

    // Most installs of the last 30 days first, then newest
    function byInstalls(a: var, b: var): real {
        const popular = addons.popular
        return (popular[b.id]?.month ?? 0) - (popular[a.id]?.month ?? 0) || b.released.localeCompare(a.released)
    }

    function plural(type: string): string {
        switch (type) {
        case "widget": return qsTr("Widgets")
        case "theme": return qsTr("Themes")
        case "layout": return qsTr("Layouts")
        case "config": return qsTr("Configs")
        default: return ""
        }
    }

    function typeGlyph(type: string): string {
        switch (type) {
        case "theme": return "\uE790"
        case "layout": return "\uE75A"
        case "config": return "\uE7F4"
        default: return "\uECA5"
        }
    }

    function typeName(type: string): string {
        return type.charAt(0).toUpperCase() + type.slice(1)
    }
}
