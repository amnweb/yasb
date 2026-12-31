import QtQuick
import Yasb
import Yasb.AppWindow

// The state of the window and the colors shared by its pages
QtObject {
    id: state

    required property Addons addons
    // Cached here, because every access to addons.addons or addons.popular copies the whole list from C++
    readonly property var allAddons: addons.addons
    readonly property var popular: addons.popular
    // all, widget, theme, layout, config, help or installed
    property string section: "all"
    // The addon on the detail page, or null
    property var shown: null
    // The author whose page is open, or an empty string
    property string author
    // The search text of the results page
    property string query
    property real pageMargin
    property real detailMargin
    readonly property int columnGap: 16
    readonly property int rowGap: 32
    readonly property int cardHeight: 220
    readonly property bool searching: query.trim() !== ""
    property var past: []
    property var here: null
    readonly property bool canGoBack: past.length > 0

    onSectionChanged: Qt.callLater(record)
    onShownChanged: Qt.callLater(record)
    onAuthorChanged: Qt.callLater(record)
    onQueryChanged: Qt.callLater(record)
    Component.onCompleted: here = { section: section, shown: shown, author: author, query: query }

    // The easing curve Windows uses for elements that move from one position to another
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

    // Returns install, update or installed
    function action(addon: var): string {
        const row = installedRow(addon.id)
        return row === null ? "install" : row.update > 0 ? "update" : "installed"
    }

    // Whether an addon of this type can be installed or updated now. A config can't be installed at the same time as
    // other addons.
    function canStart(type: string): bool {
        return type === "config" ? addons.busy.length === 0 : !addons.configBusy
    }

    function record() {
        if (section === "all" && shown === null && author === "" && !searching) {
            past = []
            here = { section: section, shown: shown, author: author, query: query }
            return
        }
        if (here.section === section && here.author === author && here.query === query
            && (here.shown?.id ?? "") === (shown?.id ?? ""))
            return
        past = [...past, here]
        here = { section: section, shown: shown, author: author, query: query }
    }

    function back() {
        if (past.length === 0)
            return
        here = past[past.length - 1]
        past = past.slice(0, -1)
        section = here.section
        shown = here.shown
        author = here.author
        query = here.query
    }

    function showSection(name: string) {
        section = name
        query = ""
        showAuthor("")
    }

    function showAuthor(name: string) {
        author = name
        shown = null
    }

    function number(value: int): string {
        return value.toLocaleString(Qt.locale(), "f", 0)
    }

    // Converts 2026-11-22 to 22 Nov 2026
    function date(text: string, format = "d MMM yyyy"): string {
        const parsed = new Date(`${text}T00:00:00`)
        return isNaN(parsed) ? text : Qt.formatDate(parsed, format)
    }

    // The number of columns if every card is at least 160 px wide
    function columns(width: real): int {
        return Math.max(1, Math.min(8, Math.floor(width / (160 + columnGap))))
    }

    function find(text: string): var {
        const words = text.trim().toLowerCase()
        return allAddons.filter(addon => [addon.title, addon.id, addon.description, addon.author, addon.type]
            .some(field => field.toLowerCase().includes(words)))
    }

    // Sorts by the installs of the last 30 days, then by date
    function byInstalls(a: var, b: var): real {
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
