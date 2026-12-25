import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts

Window {
    id: window

    property string heading
    property string message
    property string details
    property bool detailsShown: false

    readonly property int shadowRoom: 64
    readonly property bool light: Application.styleHints.colorScheme === Qt.Light

    title: "YASB"
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.NoDropShadowWindowHint
    color: "transparent"
    width: card.width + 2 * shadowRoom

    onVisibleChanged: {
        if (!visible)
            return
        const fullHeight = card.height + (details !== "" ? detailsItem.fullHeight : 0)
        height = fullHeight + 2 * shadowRoom
        x = screen.virtualX + (screen.width - width) / 2
        y = screen.virtualY + Math.min((screen.height - card.height) / 2, screen.height - fullHeight) - shadowRoom
        enter.start()
    }

    ParallelAnimation {
        id: enter

        OpacityAnimator { target: card; from: 0; to: 1; duration: 83 }
        ScaleAnimator { target: card; from: 1.05; to: 1; duration: 250; easing.type: Easing.BezierSpline; easing.bezierCurve: [0, 0, 0, 1, 1, 1] }
    }

    ParallelAnimation {
        id: exit

        onFinished: window.close()

        OpacityAnimator { target: card; from: 1; to: 0; duration: 83 }
        ScaleAnimator { target: card; from: 1; to: 1.05; duration: 167; easing.type: Easing.BezierSpline; easing.bezierCurve: [0, 0, 0, 1, 1, 1] }
    }

    Item {
        id: card

        x: window.shadowRoom
        y: window.shadowRoom
        width: 520
        height: layout.implicitHeight
        opacity: 0

        DragHandler {
            target: null
            onActiveChanged: if (active) window.startSystemMove()
        }

        RectangularShadow {
            anchors.fill: parent
            radius: 8
            blur: 40
            offset.y: 14
            color: window.light ? "#40000000" : "#90000000"
        }

        Rectangle {
            anchors.fill: parent
            radius: 8
            color: window.light ? "white" : Qt.tint(palette.window, "#0dffffff")
        }

        ColumnLayout {
            id: layout

            anchors.fill: parent
            spacing: 0

            ColumnLayout {
                Layout.fillWidth: true
                Layout.margins: 24
                spacing: 0

                RowLayout {
                    Layout.bottomMargin: 20
                    visible: window.heading !== ""
                    spacing: 10

                    Label {
                        Layout.alignment: Qt.AlignTop
                        Layout.preferredHeight: headingLabel.implicitHeight / headingLabel.lineCount
                        verticalAlignment: Text.AlignVCenter
                        text: "\uEB90"
                        color: window.light ? "#c42b1c" : "#ff99a4"
                        font.family: "Segoe Fluent Icons"
                        font.pixelSize: 20
                    }

                    Label {
                        id: headingLabel

                        Layout.fillWidth: true
                        text: window.heading
                        wrapMode: Text.Wrap
                        font.pixelSize: 18
                        font.weight: Font.DemiBold
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: window.message
                    wrapMode: Text.Wrap
                }

                Item {
                    id: detailsItem

                    readonly property real fullHeight: detailsView.y + detailsView.height

                    Layout.fillWidth: true
                    implicitHeight: window.detailsShown ? fullHeight : 0
                    visible: implicitHeight > 0
                    clip: true

                    Behavior on implicitHeight {
                        NumberAnimation { duration: 83; easing.type: Easing.BezierSpline; easing.bezierCurve: [0, 0, 0, 1, 1, 1] }
                    }

                    ScrollView {
                        id: detailsView

                        y: 12
                        width: card.width - 48
                        contentWidth: availableWidth
                        height: Math.min(detailsArea.implicitHeight, 240)

                        TextArea {
                            id: detailsArea

                            text: window.details
                            font.pixelSize: 13
                            readOnly: true
                            selectByMouse: true
                            wrapMode: TextEdit.Wrap
                            font.family: "Consolas"
                        }
                    }
                }
            }

            DialogButtonBox {
                Layout.fillWidth: true
                standardButtons: DialogButtonBox.Ok
                defaultStandardButton: DialogButtonBox.Ok
                onAccepted: exit.start()
                Component.onCompleted: {
                    if (window.details === "") {
                        removeItem(detailsButton)
                        removeItem(copyButton)
                    }
                }

                Button {
                    id: detailsButton

                    text: window.detailsShown ? qsTr("Hide details") : qsTr("Show details")
                    DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                    onClicked: window.detailsShown = !window.detailsShown
                }

                Button {
                    id: copyButton

                    text: qsTr("Copy details")
                    DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                    onClicked: {
                        detailsArea.selectAll()
                        detailsArea.copy()
                        detailsArea.deselect()
                    }
                }
            }
        }

        Rectangle {
            anchors.fill: parent
            radius: 8
            color: "transparent"
            border.color: "#66757575"
        }
    }

    Shortcut {
        sequence: "Escape"
        onActivated: exit.start()
    }
}
