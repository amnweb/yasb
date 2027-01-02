import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.AppWindow

Item {
    id: page

    required property AddonsState host
    readonly property string error: host.addons.error

    ColumnLayout {
        anchors.centerIn: parent
        spacing: 12

        Glyph {
            Layout.alignment: Qt.AlignHCenter
            Layout.bottomMargin: 8
            text: "\uF384"
            font.pixelSize: 64
            color: Colors.secondaryText
        }

        Label {
            Layout.fillWidth: true
            text: qsTr("Couldn't load the addons")
            font.pixelSize: 32
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
        }

        Label {
            Layout.fillWidth: true
            text: page.error.charAt(0).toUpperCase() + page.error.slice(1)
            font.pixelSize: 16
            color: Colors.secondaryText
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
        }

        Button {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 8
            text: qsTr("Try again")
            highlighted: true
            enabled: page.host.addons.state !== Addons.Loading
            onClicked: page.host.addons.refresh()
        }
    }
}
