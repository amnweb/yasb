import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb

Window {
    id: window

    required property Cloud cloud

    readonly property bool dark: Application.styleHints.colorScheme === Qt.Dark

    // Set when Windows draws Mica behind the window, from Windows 11 22H2 on; until then it has the style's colour
    property bool mica: false

    title: "YASB Cloud"
    color: mica ? "transparent" : palette.window
    minimumWidth: 820
    minimumHeight: 480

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

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: ["loading", "connect", "backups", "settings"].indexOf(window.cloud.page)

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

        // Who is signed in, what the plan allows, and how much of it is used
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 48
            visible: window.cloud.page === "backups" || window.cloud.page === "settings"
            color: {
                switch (window.cloud.accountState) {
                case "critical": return window.dark ? "#442726" : "#fde7e9"
                case "caution": return window.dark ? "#433519" : "#fff4ce"
                default: return window.dark ? Qt.alpha("#ffffff", 0.05) : "#ffffff"
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: window.dark ? Qt.alpha("#ffffff", 0.08) : Qt.alpha("#000000", 0.06)
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 16
                spacing: 10

                Caption {
                    Layout.fillWidth: true
                    text: window.cloud.accountDetails
                    elide: Text.ElideRight
                    wrapMode: Text.NoWrap
                }

                Caption {
                    text: window.cloud.accountEmail
                    wrapMode: Text.NoWrap
                }

                Button {
                    text: qsTr("Manage account")
                    onClicked: window.cloud.manageAccount()
                }

                Button {
                    text: qsTr("Sign out")
                    onClicked: window.cloud.signOut()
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

        function onMessageRequested(title: string, message: string) {
            messageDialog.title = title
            messageDialog.message = message
            messageDialog.open()
        }
    }
}
