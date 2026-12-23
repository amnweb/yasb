import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.AppWindow

TitleBarWindow {
    id: window

    required property Cloud cloud

    readonly property bool signedIn: cloud.page === "backups" || cloud.page === "settings"

    title: "YASB Cloud"
    minimumWidth: 820
    minimumHeight: 480
    searchVisible: cloud.page === "backups"
    searchPlaceholder: qsTr("Search backups")
    searchMaximumLength: 20
    onSearchTextChanged: searchDelay.restart()
    titleBarItems: [
        Account {
            visible: window.signedIn
            cloud: window.cloud
        }
    ]

    // A share of the free area of the screen, no less than the content needs and no more than it can use
    function fit(free: real, share: real, least: real, most: real): real {
        return Math.min(free, Math.max(least, Math.min(most, Math.round(free * share))))
    }

    Component.onCompleted: {
        // desktopAvailable spans every screen, so it is cut to the screen the window opens on
        width = fit(Math.min(screen.width, screen.desktopAvailableWidth), 0.75, minimumWidth, 1200)
        height = fit(Math.min(screen.height, screen.desktopAvailableHeight), 0.8, minimumHeight, 800)
        x = screen.virtualX + (screen.width - width) / 2
        y = screen.virtualY + (screen.height - height) / 2
    }

    onClosing: cloud.shutdown()

    Timer {
        id: searchDelay

        interval: 300
        onTriggered: window.cloud.search(window.searchText)
    }

    RowLayout {
        anchors.fill: parent
        anchors.topMargin: window.titleBarHeight
        spacing: 0

        ColumnLayout {
            Layout.fillWidth: false
            Layout.preferredWidth: 68
            Layout.fillHeight: true
            Layout.margins: 4
            visible: window.signedIn
            spacing: 4

            RailItem {
                glyph: "\uf760"
                text: qsTr("Backups")
                chosen: window.cloud.page === "backups"
                selectionDown: window.cloud.page === "settings"
                onClicked: window.cloud.closeSettings()
            }

            Item {
                Layout.fillHeight: true
            }

            RailItem {
                glyph: "\uE713"
                text: qsTr("Settings")
                chosen: window.cloud.page === "settings"
                selectionDown: window.cloud.page === "settings"
                onClicked: window.cloud.openSettings()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            topLeftRadius: 8
            color: window.signedIn ? Colors.layerFill : "transparent"
            border.color: window.signedIn ? Colors.cardStroke : "transparent"

            StackLayout {
                id: pages

                property bool built: false

                anchors.fill: parent
                currentIndex: ["loading", "connect", "backups", "settings"].indexOf(window.cloud.page)
                transform: Translate {
                    id: shift
                }
                Component.onCompleted: built = true
                onCurrentIndexChanged: {
                    if (!built)
                        return
                    entrance.complete()
                    entrance.restart()
                }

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

                Item {
                    BusyIndicator {
                        anchors.centerIn: parent
                        width: 48
                        height: 48
                        running: window.cloud.page === "loading"
                    }
                }

                ConnectPage {
                    cloud: window.cloud
                }

                BackupsPage {
                    cloud: window.cloud
                }

                SettingsPage {
                    cloud: window.cloud
                }
            }
        }
    }

    Dialog {
        id: messageDialog

        property string message

        anchors.centerIn: Overlay.overlay
        width: Math.min(460, window.width - 48)
        modal: true
        standardButtons: Dialog.Ok

        Label {
            width: messageDialog.availableWidth
            text: messageDialog.message
            wrapMode: Text.Wrap
        }
    }

    Connections {
        target: window.cloud

        function onPageChanged() {
            if (window.cloud.page === "connect")
                window.searchText = ""
        }

        function onMessageRequested(title: string, message: string) {
            messageDialog.title = title
            messageDialog.message = message
            messageDialog.open()
        }
    }
}
