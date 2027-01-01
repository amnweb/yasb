pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import Yasb
import Yasb.Bar
import Yasb.Themes

Item {
    id: glucoseWidget

    component Settings: QtObject {
        required property Theme theme

        property string host: ""
        property string secret: ""
        property string secretEnvName: ""
        property string units: "mmol/l"
        property real minRange: 4.0
        property real maxRange: 9.0
        property int updateInterval: 60000
        property bool notifyOnError: false

        // Placeholders: {sgv}, {sgv_delta}, {delta_time_in_minutes}, {direction}
        property string label: "{sgv} {direction}"
        property string errorLabel: "{error}"
        property string tooltip: "({sgv_delta}) {delta_time_in_minutes} min"
        property string icon: "\U0001fa78"
        property var directionIcons: ({
            DoubleUp: "\u2b06\ufe0f\u2b06\ufe0f",
            SingleUp: "\u2b06\ufe0f",
            FortyFiveUp: "\u2197\ufe0f",
            Flat: "\u27a1\ufe0f",
            FortyFiveDown: "\u2198\ufe0f",
            SingleDown: "\u2b07\ufe0f",
            DoubleDown: "\u2b07\ufe0f\u2b07\ufe0f",
        })
        property int iconSize: theme.bar.iconFont.pixelSize
        property color inRangeColor: theme.colors.text
        property color outOfRangeColor: theme.colors.critical
        property color errorColor: theme.colors.critical
        property font font
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: glucoseWidget.theme
    }

    readonly property bool hasError: service.error !== ""
    readonly property string directionGlyph: String(settings.directionIcons?.[service.direction] ?? service.direction)
    readonly property color activeColor: {
        if (hasError)
            return settings.errorColor
        if (service.hasData && !service.inRange)
            return settings.outOfRangeColor
        return settings.inRangeColor
    }

    function formatTemplate(template: string): string {
        if (hasError)
            return template.replace(/\{error\}/g, service.error)
        return template.replace(/\{(sgv|sgv_delta|delta_time_in_minutes|direction)\}/g, (_, key) => {
            switch (key) {
            case "sgv":
                return service.hasData ? service.sgv : "--"
            case "sgv_delta":
                return service.hasData ? service.sgvDelta : "--"
            case "delta_time_in_minutes":
                return String(service.deltaMinutes)
            case "direction":
                return directionGlyph
            default:
                return ""
            }
        }).trim()
    }

    implicitWidth: row.implicitWidth
    implicitHeight: row.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Glucose Monitor, %1").arg(formatTemplate(hasError ? settings.errorLabel : settings.label))
    Accessible.onPressAction: service.openCgm()
    Keys.onReturnPressed: service.openCgm()
    Keys.onSpacePressed: service.openCgm()

    readonly property QtObject service: glucoseWidget.bar.context.createService("GlucoseService", glucoseWidget)
    Binding { target: glucoseWidget.service; property: "host"; value: glucoseWidget.settings.host }
    Binding { target: glucoseWidget.service; property: "secret"; value: glucoseWidget.settings.secret }
    Binding { target: glucoseWidget.service; property: "secretEnvName"; value: glucoseWidget.settings.secretEnvName }
    Binding { target: glucoseWidget.service; property: "units"; value: glucoseWidget.settings.units }
    Binding { target: glucoseWidget.service; property: "minRange"; value: glucoseWidget.settings.minRange }
    Binding { target: glucoseWidget.service; property: "maxRange"; value: glucoseWidget.settings.maxRange }
    Binding { target: glucoseWidget.service; property: "updateInterval"; value: glucoseWidget.settings.updateInterval }
    Binding { target: glucoseWidget.service; property: "notifyOnError"; value: glucoseWidget.settings.notifyOnError }
    Binding { target: glucoseWidget.service; property: "active"; value: glucoseWidget.visible && (glucoseWidget.Window.window?.visible ?? true) }

    Row {
        id: row

        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            visible: glucoseWidget.settings.icon !== ""
            text: glucoseWidget.settings.icon
            textFormat: Text.PlainText
            color: glucoseWidget.activeColor
            font.family: glucoseWidget.settings.iconFont.family
            font.weight: glucoseWidget.settings.iconFont.weight
            font.variableAxes: glucoseWidget.settings.iconFont.variableAxes
            font.pixelSize: glucoseWidget.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && (!glucoseWidget.bar.vertical || glucoseWidget.settings.icon === "")
            text: glucoseWidget.formatTemplate(glucoseWidget.hasError ? glucoseWidget.settings.errorLabel : glucoseWidget.settings.label)
            textFormat: Text.PlainText
            color: glucoseWidget.activeColor
            font: glucoseWidget.settings.font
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
                service.openCgm()
            else
                service.refresh()
        }
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: glucoseWidget.settings.tooltip !== "" && area.containsMouse
        delay: 400
        text: glucoseWidget.hasError ? service.error : glucoseWidget.formatTemplate(glucoseWidget.settings.tooltip)
        x: glucoseWidget.bar.edge === "left" ? glucoseWidget.width + 6
            : glucoseWidget.bar.edge === "right" ? -implicitWidth - 6
            : (glucoseWidget.width - implicitWidth) / 2
        y: glucoseWidget.bar.vertical ? (glucoseWidget.height - implicitHeight) / 2
            : glucoseWidget.bar.edge === "bottom" ? -implicitHeight - 6 : glucoseWidget.height + 6
    }
}
