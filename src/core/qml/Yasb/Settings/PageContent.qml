import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: page

    default property alias content: column.data

    component Heading: Label {
        Layout.leftMargin: 1
        Layout.topMargin: 26
        Layout.bottomMargin: 2
        font.pixelSize: 14
        font.weight: Font.DemiBold
    }

    leftPadding: Math.max(36, (width - 1000) / 2)
    rightPadding: leftPadding
    contentWidth: availableWidth
    contentHeight: column.y + column.implicitHeight + 36

    ColumnLayout {
        id: column

        y: 24
        width: page.availableWidth
        spacing: 4
    }
}
