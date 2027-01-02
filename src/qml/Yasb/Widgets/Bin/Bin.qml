import QtQuick
import QtQuick.Controls
import Yasb
import Yasb.Bar
import Yasb.Themes

Item {
    id: bin

    component Settings: QtObject {
        required property Theme theme

        // The text next to the icon. Empty for no text. Placeholders: {count} is the number of items and {size} their
        // size, for example 340 MB.
        property string label: ""
        // Icons for a Recycle Bin with items and for an empty one, using iconFont
        property string icon: "\ue74d"
        property string emptyIcon: "\ue74d"
        property int iconSize: theme.bar.iconFont.pixelSize
        // Show the number of items and their size in a tooltip
        property bool tooltip: true
        // Colors of the icon and label for a Recycle Bin with items and for an empty one
        property color textColor: theme.colors.text
        property color emptyColor: theme.colors.textTertiary
        // Text on the bar uses the font of the bar. Properties set here override it.
        property font font
        // Icons use the icon font of the theme. Properties set here override it.
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: bin.theme
    }

    readonly property bool dark: theme.dark
    readonly property string edge: bar.edge
    readonly property bool empty: service.itemCount === 0
    readonly property color color: empty ? settings.emptyColor : settings.textColor
    readonly property string description: empty ? qsTr("Recycle Bin is empty")
        : service.itemCount === 1 ? qsTr("1 item, %1").arg(size(service.sizeBytes))
        : qsTr("%1 items, %2").arg(service.itemCount).arg(size(service.sizeBytes))

    function size(bytes: real): string {
        const units = ["B", "KB", "MB", "GB", "TB"]
        let index = 0
        while (index < units.length - 1 && bytes >= 1024) {
            bytes /= 1024
            ++index
        }
        return `${bytes.toFixed(index === 0 || bytes >= 100 ? 0 : 1)} ${units[index]}`
    }

    implicitWidth: row.implicitWidth
    implicitHeight: row.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: description
    Accessible.onPressAction: service.open()
    Keys.onReturnPressed: service.open()
    Keys.onSpacePressed: service.open()

    RecycleBin { id: service }

    Row {
        id: row

        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 4

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            text: bin.empty ? bin.settings.emptyIcon : bin.settings.icon
            color: bin.color
            font.family: bin.settings.iconFont.family
            font.weight: bin.settings.iconFont.weight
            font.variableAxes: bin.settings.iconFont.variableAxes
            font.pixelSize: bin.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && !bin.bar.vertical
            text: bin.settings.label.replace("{count}", String(service.itemCount)).replace("{size}", bin.size(service.sizeBytes))
            textFormat: Text.PlainText
            color: bin.color
            font: bin.settings.font
        }
    }

    MouseArea {
        id: area

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            if (mouse.button === Qt.LeftButton)
                service.open()
            else if (!bin.empty)
                service.empty()
        }
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: bin.settings.tooltip && area.containsMouse
        delay: 400
        text: bin.description
        // On the side facing away from the screen edge
        x: bin.edge === "left" ? bin.width + 6 : bin.edge === "right" ? -implicitWidth - 6 : (bin.width - implicitWidth) / 2
        y: bin.bar.vertical ? (bin.height - implicitHeight) / 2 : bin.edge === "bottom" ? -implicitHeight - 6 : bin.height + 6
    }
}
