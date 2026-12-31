import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: bar

    property string title
    property string message
    property string severity: "informational"

    readonly property bool dark: Application.styleHints.colorScheme === Qt.Dark
    readonly property bool warning: severity === "warning"
    readonly property bool critical: severity === "critical"

    implicitHeight: content.implicitHeight + 24
    radius: 4
    color: critical ? (dark ? "#442726" : "#fde7e9") : warning ? (dark ? "#433519" : "#fff4ce")
        : (dark ? Qt.alpha("#ffffff", 0.03) : Qt.alpha("#f6f6f6", 0.5))
    border.color: Qt.alpha("#000000", dark ? 0.1 : 0.06)

    SystemPalette {
        id: system
    }

    RowLayout {
        id: content

        anchors.fill: parent
        anchors.margins: 12
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        spacing: 12

        // Aligned with the first line of the text, because long messages have several lines
        Rectangle {
            Layout.alignment: Qt.AlignTop
            Layout.topMargin: Math.round((lineMetrics.height - height) / 2)
            Layout.preferredWidth: 16
            Layout.preferredHeight: 16
            radius: 8
            color: bar.critical ? (bar.dark ? "#ff99a4" : "#c42b1c") : bar.warning ? (bar.dark ? "#fce100" : "#9d5d00")
                : system.accent

            Label {
                anchors.centerIn: parent
                text: bar.critical ? "\uF13D" : bar.warning ? "!" : "i"
                color: bar.dark ? "#000000" : "#ffffff"
                font.family: bar.critical ? "Segoe Fluent Icons" : titleLabel.font.family
                font.pixelSize: bar.critical ? 16 : 11
                font.weight: Font.Bold
            }
        }

        Flow {
            id: titleAndMessage

            Layout.fillWidth: true

            Label {
                id: titleLabel

                width: Math.min(implicitWidth, titleAndMessage.width)
                rightPadding: 12
                text: bar.title
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap

                FontMetrics {
                    id: lineMetrics

                    font: titleLabel.font
                }
            }

            Label {
                width: Math.min(implicitWidth, titleAndMessage.width)
                visible: text !== ""
                text: bar.message
                wrapMode: Text.Wrap
            }
        }
    }
}
