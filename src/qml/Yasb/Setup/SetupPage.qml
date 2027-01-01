import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Templates as T
import Yasb.AppWindow

// A page of the setup with title, description and scrollable content
Item {
    id: page

    property string title
    property string description
    default property alias content: column.data
    // Used by the widgets page to scroll while a widget is dragged
    readonly property T.ScrollBar scrollBar: scroll.ScrollBar.vertical

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 24
        // Space for the Back and Next buttons
        anchors.bottomMargin: 72
        spacing: 4

        Label {
            Layout.fillWidth: true
            text: page.title
            font.pixelSize: 24
            font.weight: Font.DemiBold
        }

        Caption {
            Layout.fillWidth: true
            text: page.description
            font.pixelSize: 13
        }

        ScrollView {
            id: scroll

            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.topMargin: 16
            contentWidth: availableWidth
            // Hidden, so that it doesn't cover the content. The mouse wheel still works.
            ScrollBar.vertical.policy: ScrollBar.AlwaysOff

            ColumnLayout {
                id: column

                width: scroll.availableWidth
                spacing: 4
            }
        }
    }
}
