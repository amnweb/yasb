pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.AppWindow
import Yasb.Cloud

TitleBarWindow {
    id: window

    required property ConfigEditor config
    property string page: "bar"
    readonly property bool broken: config.problem !== ""

    width: 1000
    height: 680
    minimumWidth: 860
    minimumHeight: 540
    title: qsTr("YASB Settings")
    searchVisible: false
    titleBarCovered: barMenu.visible
    titleBarItems: [
        Button {
            id: barButton

            visible: !window.broken
            text: window.config.bar
            implicitWidth: implicitContentWidth + leftPadding + rightPadding
            onClicked: barMenu.visible ? barMenu.close() : barMenu.open()

            contentItem: Row {
                spacing: 8

                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, 240)
                    text: barButton.text
                    color: barButton.down ? Colors.secondaryText : palette.windowText
                    elide: Text.ElideRight
                }

                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 12
                    horizontalAlignment: Text.AlignHCenter
                    text: "\uE70D"
                    font.family: "Segoe Fluent Icons"
                    font.pixelSize: 10
                    renderType: Text.CurveRendering
                    color: barButton.hovered || barButton.down ? Colors.tertiaryText : Colors.secondaryText
                }
            }

            FadeMenu {
                id: barMenu

                x: barButton.width - width
                y: barButton.height + 4
                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent

                Instantiator {
                    model: window.config.bars
                    delegate: MenuItem {
                        required property string modelData

                        text: modelData
                        checkable: true
                        autoExclusive: true
                        checked: modelData === window.config.bar
                        onTriggered: window.config.selectBar(modelData)
                    }
                    onObjectAdded: (index, item) => barMenu.insertItem(index, item)
                    onObjectRemoved: (_index, item) => barMenu.removeItem(item)
                }

                MenuSeparator {}

                MenuItem {
                    text: qsTr("New bar")
                    onTriggered: nameDialog.ask("")
                }
            }
        }
    ]
    onPageChanged: entrance.restart()
    onActiveChanged: {
        if (active)
            config.refresh()
    }
    Component.onCompleted: {
        x = screen.virtualX + (screen.width - width) / 2
        y = screen.virtualY + (screen.height - height) / 2
    }

    component Section: RailItem {
        required property string name

        chosen: window.page === name
        selectionDown: window.page === "widgets"
        onClicked: window.page = name
    }

    component Program: RailItem {
        required property string file

        visible: window.config.isInstalled(file)
        onClicked: window.config.openProgram(file)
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
            spacing: 4

            Section {
                name: "bar"
                glyph: "\uE7F4"
                text: qsTr("Bar")
            }

            Section {
                name: "widgets"
                glyph: "\uECA5"
                text: qsTr("Widgets")
            }

            Item {
                Layout.fillHeight: true
            }

            Program {
                file: "yasb_addons.exe"
                glyph: "\uEA86"
                text: qsTr("Addons")
            }

            Program {
                file: "yasb_cloud.exe"
                glyph: "\uE753"
                text: qsTr("Cloud")
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            topLeftRadius: 8
            color: Colors.layerFill
            border.color: Colors.cardStroke

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                InfoBar {
                    Layout.fillWidth: true
                    Layout.margins: 36
                    Layout.topMargin: 24
                    Layout.bottomMargin: 0
                    visible: window.config.saveProblem !== ""
                    severity: "critical"
                    title: qsTr("Couldn't save config.yaml")
                    message: window.config.saveProblem
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    ParallelAnimation {
                        id: entrance

                        NumberAnimation {
                            target: content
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

                    StackLayout {
                        id: content

                        anchors.fill: parent
                        currentIndex: window.page === "widgets" ? 1 : 0
                        visible: !window.broken
                        transform: Translate {
                            id: shift
                        }

                        BarPage {
                            config: window.config
                            onRenameRequested: nameDialog.ask(window.config.bar)
                        }

                        WidgetsPage {
                            config: window.config
                        }
                    }

                    ColumnLayout {
                        anchors.centerIn: parent
                        width: Math.min(520, parent.width - 48)
                        spacing: 8
                        visible: window.broken

                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: window.config.problem
                            font.pixelSize: 20
                            font.weight: Font.DemiBold
                        }

                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.maximumWidth: parent.width
                            Layout.maximumHeight: 200
                            text: window.config.problemDetails.trim()
                            color: Colors.secondaryText
                            wrapMode: Text.Wrap
                            elide: Text.ElideRight
                        }

                        Button {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.topMargin: 8
                            text: qsTr("Open config.yaml")
                            onClicked: window.config.openConfig()
                        }
                    }
                }
            }
        }
    }

    Dialog {
        id: nameDialog

        property string renamed
        readonly property string name: field.text.trim()
        readonly property bool used: name !== renamed && window.config.bars.includes(name)

        function ask(bar: string): void {
            let number = window.config.bars.length + 1
            while (window.config.bars.includes(`bar-${number}`))
                number++
            renamed = bar
            field.text = bar || `bar-${number}`
            open()
            field.selectAll()
            field.forceActiveFocus()
        }

        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 420
        modal: true
        popupType: Popup.Item
        title: renamed === "" ? qsTr("New bar") : qsTr("Rename %1").arg(renamed)
        onClosed: {
            if (result !== Dialog.Accepted)
                return
            if (renamed === "")
                window.config.newBar(name)
            else if (name !== renamed)
                window.config.renameBar(name)
        }

        ColumnLayout {
            width: nameDialog.availableWidth
            spacing: 8

            TextField {
                id: field

                Layout.fillWidth: true
                Accessible.name: qsTr("Name")
                onAccepted: {
                    if (acceptButton.enabled)
                        nameDialog.accept()
                }
            }

            Caption {
                Layout.fillWidth: true
                text: nameDialog.used ? qsTr("This name is already used") : " "
            }
        }

        footer: DialogButtonBox {
            defaultButton: acceptButton

            Button {
                id: acceptButton

                text: nameDialog.renamed === "" ? qsTr("Create") : qsTr("Rename")
                enabled: nameDialog.name !== "" && !nameDialog.used
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }

            Button {
                text: qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }
    }
}
