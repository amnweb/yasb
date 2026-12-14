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
    readonly property bool searching: query.trim() !== ""
    property var past: []
    property var here: null
    readonly property bool canGoBack: past.length > 0

    onSectionChanged: Qt.callLater(record)
    onShownChanged: Qt.callLater(record)
    onSearchingChanged: Qt.callLater(record)
    Component.onCompleted: here = { section: section, shown: shown }

    readonly property color cardHover: Colors.dark ? Qt.alpha("#ffffff", 0.0837) : Qt.alpha("#f9f9f9", 0.5)
    readonly property color divider: Colors.dark ? Qt.alpha("#ffffff", 0.0837) : Qt.alpha("#000000", 0.0803)
    readonly property color cautionBackground: Colors.dark ? "#433519" : "#fff4ce"
    // Text on the accent colour
    readonly property color textOnAccent: Colors.dark ? "#000000" : "#ffffff"

    signal actRequested(var addon)
    signal linkRequested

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

    function typeName(type: string): string {
        return type.charAt(0).toUpperCase() + type.slice(1)
    }
}
