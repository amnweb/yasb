pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.AppWindow

TitleBarWindow {
    id: window

    required property Addons addons
    property string startSection: "all"
    property string startAddon

    title: qsTr("YASB Addons")
    minimumWidth: 860
    minimumHeight: 540
    canGoBack: browsing.canGoBack
    titleBarCover: detail.viewing ? contentItem : searchPopup.visible ? searchPopup.background : null
    searchPlaceholder: qsTr("Search YASB addons")
    searchMaximumLength: 24
    onBack: browsing.back()
    onSearchTextChanged: if (searchText === "" && pages.view === "search")
        browsing.query = ""
    searchField.Keys.forwardTo: [searchPopup.contentItem]

    // Returns a share of the available size, limited to the range between least and most
    function fit(free: real, share: real, least: real, most: real): real {
        return Math.min(free, Math.max(least, Math.min(most, Math.round(free * share))))
    }

    function openAddon(id: string) {
        if (addons.state === Addons.Loading) {
            startAddon = id
            return
        }
        const addon = browsing.allAddons.find(row => row.id === id)
        if (addon)
            browsing.shown = addon
    }

    Component.onCompleted: {
        // desktopAvailable includes all screens, so limit it to the screen of this window
        width = fit(Math.min(screen.width, screen.desktopAvailableWidth), 0.75, minimumWidth, 1500)
        height = fit(Math.min(screen.height, screen.desktopAvailableHeight), 0.8, minimumHeight, 960)
        x = screen.virtualX + (screen.width - width) / 2
        y = screen.virtualY + (screen.height - height) / 2
    }

    component Section: RailItem {
        required property string name

        chosen: browsing.section === name && !browsing.searching
        selectionDown: window.selectionDown
        onClicked: {
            window.searchText = ""
            browsing.showSection(name)
        }
    }

    SystemPalette {
        id: system
    }

    SearchPopup {
        id: searchPopup

        parent: window.searchField
        host: browsing
        field: window.searchField
        behind: body
    }

    // The sections in the order of the rail, and whether the last selection was further down
    readonly property list<string> railOrder: ["all", "widget", "theme", "config", "layout", "help", "installed",
        "settings"]
    property bool selectionDown: true
    property string lastSection: startSection

    Connections {
        target: browsing

        function onSectionChanged() {
            window.selectionDown = window.railOrder.indexOf(browsing.section) > window.railOrder.indexOf(window.lastSection)
            window.lastSection = browsing.section
        }
    }

    Connections {
        target: browsing
        enabled: window.startAddon !== ""

        function onAllAddonsChanged() {
            browsing.shown = browsing.allAddons.find(row => row.id === window.startAddon) ?? null
            window.startAddon = ""
        }
    }

    Shortcut {
        sequence: "Alt+Left"
        onActivated: browsing.back()
    }

    TapHandler {
        acceptedButtons: Qt.BackButton
        onTapped: browsing.back()
    }

    AddonsState {
        id: browsing

        addons: window.addons
        section: window.startSection
        onQueryChanged: window.searchText = query
        // Limits the content to a width of 1860
        pageMargin: Math.max(36, Math.floor((content.width - 1860) / 2))
        detailMargin: Math.max(window.width >= 1540 ? 160 : window.width >= 908 ? 80 : 40,
            Math.floor((content.width - 1860) / 2))
        onLinkRequested: linkDialog.start()
        onActRequested: addon => {
            const run = () => browsing.action(addon) === "update" ? window.addons.update(addon.id)
                : window.addons.install(addon.id)
            if (addon.type === "config")
                configDialog.ask(addon.title, run)
            else if (browsing.action(addon) === "update" && window.addons.changed(addon.id))
                changedDialog.ask([{ title: addon.title, run: run }])
            else
                run()
        }
        onUpdateAllRequested: {
            const changed = window.addons.updateAll()
            changedDialog.ask(window.addons.installed.filter(row => changed.includes(row.id))
                .map(row => ({ title: row.title, run: () => window.addons.update(row.id) })))
        }
    }

    RowLayout {
        id: body

        anchors.fill: parent
        anchors.topMargin: window.titleBarHeight
        spacing: 0

        ColumnLayout {
            Layout.fillWidth: false
            Layout.preferredWidth: 68
            Layout.fillHeight: true
            Layout.margins: 4
            spacing: 4

            Section {
                name: "all"
                glyph: "\uE80F"
                text: qsTr("Home")
            }

            Section {
                name: "widget"
                glyph: "\uECA5"
                text: qsTr("Widgets")
            }

            Section {
                name: "theme"
                glyph: "\uE790"
                text: qsTr("Themes")
            }

            Section {
                name: "config"
                glyph: "\uE7F4"
                text: qsTr("Configs")
            }

            Section {
                name: "layout"
                glyph: "\uE75A"
                text: qsTr("Layouts")
            }

            Item {
                Layout.fillHeight: true
            }

            Section {
                name: "help"
                glyph: "\uE9CE"
                text: qsTr("How to")
            }

            Section {
                name: "installed"
                glyph: "\uEBD3"
                text: qsTr("Installed")
                badge: window.addons.installed.filter(row => row.update > 0).length
            }

            Section {
                name: "settings"
                glyph: "\uE713"
                text: qsTr("Settings")
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            CoverTone {
                id: sampler

                cover: browsing.shown ? browsing.shown.cover : ""
            }

            Rectangle {
                anchors.fill: parent
                topLeftRadius: 8
                color: Colors.dark ? Qt.alpha("#3a3a3a", 0.3) : Qt.alpha("#ffffff", 0.5)
                border.color: Colors.cardStroke
                layer.enabled: glow.visible
                layer.format: ShaderEffectSource.RGBA16F

                // The color of the cover behind the header
                Rectangle {
                    id: glow

                    readonly property real full: content.y + pages.y + detail.headerBottom + 20
                    // The visible share. It shrinks from the top when the page is scrolled.
                    property real share: 1 - Math.min(detail.scrolled, full) / full

                    x: 1
                    y: 1
                    width: parent.width - 2
                    height: full * share
                    topLeftRadius: 7
                    visible: pages.currentIndex === 2 && sampler.tone.a > 0

                    // Opening an addon scrolls back to the top, so animate this change
                    Behavior on share {
                        enabled: drillIn.running
                        NumberAnimation {
                            duration: 250
                        }
                    }

                    gradient: Gradient {
                        GradientStop {
                            position: 0
                            color: Qt.alpha(sampler.tint, 0.5 * sampler.tone.a * glow.share)
                        }

                        GradientStop {
                            position: 1
                            color: Qt.alpha(sampler.tint, 0)
                        }
                    }
                }

                Noise {
                    anchors.fill: parent
                    visible: glow.visible
                }
            }

            ColumnLayout {
                id: content

                anchors.fill: parent
                spacing: 4

                // The notice about install statistics
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: browsing.pageMargin
                    Layout.rightMargin: browsing.pageMargin
                    Layout.topMargin: 28
                    Layout.bottomMargin: 4
                    implicitHeight: noticeRow.implicitHeight + 16
                    visible: window.addons.showNotice
                    radius: 4
                    color: Colors.cardFill
                    border.color: Colors.cardStroke

                    RowLayout {
                        id: noticeRow

                        anchors.fill: parent
                        anchors.leftMargin: 16
                        anchors.rightMargin: 12
                        anchors.topMargin: 8
                        anchors.bottomMargin: 8
                        spacing: 12

                        // Info icon
                        Item {
                            Layout.alignment: Qt.AlignVCenter
                            implicitWidth: 16
                            implicitHeight: 16

                            Glyph {
                                anchors.centerIn: parent
                                text: "\uF136"
                                color: system.accent
                            }

                            Glyph {
                                anchors.centerIn: parent
                                text: "\uF13F"
                                color: Colors.dark ? "#000000" : "#ffffff"
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("<b>Install statistics</b>&nbsp;&nbsp;YASB Addons sends anonymous statistics when "
                                + "you install or update an addon, so we can see which addons people use. You can turn "
                                + "this off at any time in Settings.")
                            textFormat: Text.StyledText
                            wrapMode: Text.Wrap
                        }

                        Button {
                            text: qsTr("OK")
                            onClicked: window.addons.closeNotice()
                        }
                    }
                }

                StackLayout {
                    id: pages

                    // When this changes, the new page slides in. The detail page zooms in instead.
                    readonly property string view: browsing.shown ? browsing.shown.id
                        : browsing.author !== "" ? `author ${browsing.author}` : browsing.searching ? "search"
                        : browsing.section
                    // Prevents the animation while the window is being created
                    property bool built: false
                    readonly property int chosen: browsing.shown ? 2 : browsing.author !== "" ? 6
                        : browsing.searching ? 0
                        : browsing.section === "installed" ? 1 : browsing.section === "help" ? 3
                        : browsing.section === "settings" ? 4 : 0
                    // True from a failed request until the next successful one, so the page isn't shown while Try again
                    // is loading
                    property bool offline: window.addons.state === Addons.Failed

                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    // The Discover, addon and author pages don't work without yasb-addons
                    currentIndex: offline && [0, 2, 6].includes(chosen) ? 5 : chosen
                    transform: [
                        Translate {
                            id: shift
                        },
                        Scale {
                            id: zoom

                            origin.x: pages.width / 2
                            origin.y: pages.height / 2
                        }
                    ]
                    Component.onCompleted: built = true
                    onViewChanged: {
                        window.searchText = browsing.query
                        if (built)
                            enter()
                    }

                    function enter() {
                        entrance.complete()
                        drillIn.complete()
                        if (browsing.shown)
                            drillIn.restart()
                        else
                            entrance.restart()
                    }

                    // Show the first page when its data has been loaded
                    Connections {
                        target: window.addons

                        function onStateChanged() {
                            if (pages.offline && window.addons.state === Addons.Ready && browsing.shown) {
                                window.addons.reopen(browsing.shown.id)
                                return
                            }
                            if (window.addons.state !== Addons.Loading)
                                pages.offline = window.addons.state === Addons.Failed
                            if (window.addons.state === Addons.Ready && pages.currentIndex < 3)
                                pages.enter()
                        }
                    }

                    // An OpacityAnimator would halve the frame rate here
                    ParallelAnimation {
                        id: entrance

                        NumberAnimation {
                            target: pages
                            property: "opacity"
                            from: 0
                            to: 1
                            duration: 250
                        }

                        NumberAnimation {
                            target: shift
                            property: "y"
                            from: 24
                            to: 0
                            duration: 250
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: Colors.decelerate
                        }
                    }

                    ParallelAnimation {
                        id: drillIn

                        NumberAnimation {
                            target: pages
                            property: "opacity"
                            from: 0
                            to: 1
                            duration: 250
                        }

                        NumberAnimation {
                            target: zoom
                            properties: "xScale,yScale"
                            from: 0.94
                            to: 1
                            duration: 250
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: Colors.decelerate
                        }
                    }

                    BrowsePage {
                        host: browsing
                        arriving: entrance.running
                    }

                    InstalledPage {
                        host: browsing
                    }

                    DetailPage {
                        id: detail

                        host: browsing
                        addon: browsing.shown
                    }

                    HelpPage {
                        host: browsing
                    }

                    SettingsPage {
                        host: browsing
                    }

                    OfflinePage {
                        objectName: "offlinePage"
                        host: browsing
                    }

                    AuthorPage {
                        host: browsing
                    }
                }
            }

            AddonPreview {
                host: browsing
            }
        }
    }

    // A click outside of the search list only closes the list
    MouseArea {
        anchors.fill: body
        enabled: searchPopup.visible
    }

    Dialog {
        id: configDialog

        property string addonTitle
        property var accepted: null

        function ask(title: string, run: var) {
            addonTitle = title
            accepted = run
            open()
        }

        anchors.centerIn: Overlay.overlay
        width: Math.min(460, window.width - 48)
        modal: true
        title: qsTr("Install %1?").arg(addonTitle)
        onAccepted: accepted()

        footer: DialogButtonBox {
            Button {
                text: qsTr("Replace my config")
                highlighted: true
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }

            Button {
                text: qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }

        Label {
            width: configDialog.availableWidth
            text: qsTr("This replaces your current config. A backup is saved first, and YASB restarts.")
            wrapMode: Text.Wrap
        }
    }

    Dialog {
        id: changedDialog
        objectName: "changedDialog"

        property string addonTitle
        property var run: null
        property var waiting: []

        function ask(addons: var) {
            waiting = [...waiting, ...addons]
            if (!visible)
                next()
        }

        function next() {
            if (waiting.length === 0)
                return
            addonTitle = waiting[0].title
            run = waiting[0].run
            waiting = waiting.slice(1)
            open()
        }

        anchors.centerIn: Overlay.overlay
        width: Math.min(460, window.width - 48)
        modal: true
        title: qsTr("Update %1?").arg(addonTitle)
        onAccepted: run()
        onClosed: next()

        footer: DialogButtonBox {
            Button {
                text: qsTr("Update")
                highlighted: true
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }

            Button {
                text: qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }

        Label {
            width: changedDialog.availableWidth
            text: qsTr("You changed files in %1. Updating replaces your changes.").arg(changedDialog.addonTitle)
            wrapMode: Text.Wrap
        }
    }

    // A dialog with two steps: enter the link, then confirm the addon
    Dialog {
        id: linkDialog
        objectName: "linkDialog"

        // The addon behind the link, or an empty object until a link has been checked
        property var addon: ({})
        property bool checking: false
        property string error
        readonly property bool found: addon.id !== undefined
        readonly property int installedVersion: found ? browsing.installedRow(addon.id)?.version ?? 0 : 0

        function start() {
            addon = {}
            checking = false
            error = ""
            link.text = ""
            open()
            link.forceActiveFocus()
        }

        function check() {
            if (checking || link.text.trim() === "")
                return
            error = ""
            checking = true
            window.addons.checkLink(link.text)
        }

        function install() {
            const checked = addon
            close()
            if (checked.type === "config")
                configDialog.ask(checked.title, () => window.addons.installLink(checked))
            else
                window.addons.installLink(checked)
        }

        function back() {
            addon = {}
            link.forceActiveFocus()
        }

        anchors.centerIn: Overlay.overlay
        width: Math.min(480, window.width - 48)
        modal: true
        title: found ? qsTr("Install %1?").arg(addon.title) : qsTr("Install from a GitHub link")

        // Without roles, the buttons keep this order and don't close the dialog
        footer: DialogButtonBox {
            defaultButton: primary

            Button {
                id: primary

                text: linkDialog.found ? qsTr("Install") : qsTr("Check")
                enabled: linkDialog.found ? browsing.canStart(linkDialog.addon.type)
                    : !linkDialog.checking && link.text.trim() !== ""
                onClicked: linkDialog.found ? linkDialog.install() : linkDialog.check()

                // Shown next to the label
                BusyIndicator {
                    anchors.left: parent.left
                    anchors.leftMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    width: 16
                    height: 16
                    visible: running
                    running: linkDialog.checking
                }
            }

            Button {
                text: linkDialog.found ? qsTr("Back") : qsTr("Cancel")
                onClicked: linkDialog.found ? linkDialog.back() : linkDialog.close()
            }
        }

        ColumnLayout {
            width: linkDialog.availableWidth
            spacing: 0

            ColumnLayout {
                visible: !linkDialog.found
                spacing: 0

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Paste the link to an addon's GitHub repository.")
                    wrapMode: Text.Wrap
                }

                Label {
                    Layout.topMargin: 12
                    text: qsTr("Repository link")
                }

                Field {
                    id: link

                    Layout.fillWidth: true
                    Layout.topMargin: 8
                    onTextChanged: linkDialog.error = ""
                    onAccepted: linkDialog.check()
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 6
                    visible: linkDialog.error !== ""
                    spacing: 6

                    Glyph {
                        Layout.alignment: Qt.AlignTop
                        Layout.topMargin: 2
                        text: "\uE783"
                        font.pixelSize: 12
                        color: Colors.criticalText
                    }

                    Label {
                        Layout.fillWidth: true
                        text: linkDialog.error
                        font.pixelSize: 12
                        color: Colors.criticalText
                        wrapMode: Text.Wrap
                    }
                }
            }

            ColumnLayout {
                visible: linkDialog.found
                spacing: 12

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: addonInfo.implicitHeight + 24
                    radius: 8
                    color: Colors.cardFill
                    border.color: Colors.cardStroke

                    RowLayout {
                        id: addonInfo

                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 12

                        Rectangle {
                            Layout.alignment: Qt.AlignTop
                            Layout.preferredWidth: 32
                            Layout.preferredHeight: 32
                            radius: 4
                            color: Colors.subtleFill

                            Glyph {
                                anchors.centerIn: parent
                                text: linkDialog.addon.type === "theme" ? "\uE790"
                                    : linkDialog.addon.type === "layout" ? "\uE75A"
                                    : linkDialog.addon.type === "config" ? "\uE7F4" : "\uECA5"
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Label {
                                Layout.fillWidth: true
                                text: linkDialog.addon.title ?? ""
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }

                            Label {
                                Layout.fillWidth: true
                                text: linkDialog.found ? [browsing.typeName(linkDialog.addon.type),
                                    qsTr("Version %1").arg(linkDialog.addon.version), linkDialog.addon.id]
                                    .join("  ·  ") : ""
                                font.pixelSize: 12
                                color: Colors.secondaryText
                                elide: Text.ElideRight
                            }

                            Label {
                                Layout.fillWidth: true
                                Layout.topMargin: 4
                                text: linkDialog.addon.description ?? ""
                                wrapMode: Text.Wrap
                            }

                            RowLayout {
                                Layout.topMargin: 4
                                spacing: 4

                                Label {
                                    Layout.alignment: Qt.AlignVCenter
                                    text: (linkDialog.addon.link ?? "").replace("https://", "")
                                    font.pixelSize: 12
                                    font.underline: repositoryHover.hovered
                                    color: system.accent
                                }

                                Glyph {
                                    Layout.alignment: Qt.AlignVCenter
                                    text: "\uE8A7"
                                    font.pixelSize: 12
                                    color: system.accent
                                }

                                HoverHandler {
                                    id: repositoryHover

                                    cursorShape: Qt.PointingHandCursor
                                }

                                TapHandler {
                                    onTapped: window.addons.open(linkDialog.addon.link)
                                }
                            }
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: linkDialog.addon.exists === true
                    text: linkDialog.installedVersion > 0
                        ? qsTr("Version %1 is already installed and will be replaced.").arg(linkDialog.installedVersion)
                        : qsTr("This addon is already installed and will be replaced.")
                    wrapMode: Text.Wrap
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: warningText.implicitHeight + 24
                    radius: 4
                    color: browsing.cautionBackground
                    border.color: Colors.cardStroke

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 10

                        Glyph {
                            Layout.alignment: Qt.AlignTop
                            Layout.topMargin: 2
                            text: "\uE7BA"
                            color: Colors.cautionText
                        }

                        Label {
                            id: warningText

                            Layout.fillWidth: true
                            text: qsTr("<b>We haven't reviewed this addon.</b> It can read and change your files, so only "
                                + "install it if you trust the author.")
                            textFormat: Text.StyledText
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }
    }

    Dialog {
        id: messageDialog

        property string message
        // Messages that arrived while another one was open, as [title, message]
        property var waiting: []

        function tell(heading: string, text: string) {
            if (visible) {
                waiting = [...waiting, [heading, text]]
                return
            }
            title = heading
            message = text
            open()
        }

        anchors.centerIn: Overlay.overlay
        width: Math.min(460, window.width - 48)
        modal: true
        standardButtons: Dialog.Ok
        onClosed: {
            if (waiting.length > 0) {
                const [heading, text] = waiting[0]
                waiting = waiting.slice(1)
                tell(heading, text)
            }
        }

        Label {
            width: messageDialog.availableWidth
            text: messageDialog.message
            wrapMode: Text.Wrap
        }
    }

    Connections {
        target: window.addons

        function onMessageRequested(title: string, message: string) {
            messageDialog.tell(title, message)
        }

        // The dialog may have been closed or opened again in the meantime
        function onLinkChecked(addon: var) {
            if (linkDialog.checking)
                linkDialog.addon = addon
            linkDialog.checking = false
        }

        function onLinkFailed(error: string) {
            if (linkDialog.checking)
                linkDialog.error = error
            linkDialog.checking = false
        }
    }
}
