pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: calcWidget

    component Settings: QtObject {
        required property Theme theme

        property string icon: "\ue8ef"
        property int iconSize: theme.bar.iconFont.pixelSize
        property int maxHistory: 15
        property int decimalPlaces: 4
        property bool useDegrees: true
        property bool showHistory: true
        property bool autoCopyResult: false
        property bool tooltip: true
        property string hotkey: ""
        property color textColor: theme.colors.text
        property color resultColor: theme.colors.accent
        property font font
        property font iconFont
        iconFont.family: theme.bar.iconFont.family
        iconFont.weight: theme.bar.iconFont.weight
        iconFont.variableAxes: theme.bar.iconFont.variableAxes
        property int popupWidth: 320
        property string popupAlignment: "center"
        property color popupColor: theme.popup.background
        property color popupBorderColor: theme.popup.border
        property color popupTextColor: theme.colors.text
        property color popupSecondaryTextColor: theme.colors.textSecondary
        property color popupDividerColor: theme.colors.divider
        property color popupHoverColor: theme.colors.hover
        property color errorColor: theme.colors.critical
        property real popupRadius: theme.popup.radius
        property real popupGap: theme.popup.gap
        property int popupOpenDuration: theme.popup.openDuration
        property int popupCloseDuration: theme.popup.closeDuration
        property font popupFont
        popupFont.family: theme.popup.font.family
        popupFont.pixelSize: 13
        property font popupSmallFont
        popupSmallFont.family: theme.popup.font.family
        popupSmallFont.pixelSize: 11
        property font popupTitleFont
        popupTitleFont.family: theme.popup.font.family
        popupTitleFont.pixelSize: 16
        popupTitleFont.weight: 600
        property font popupIconFont
        popupIconFont.family: theme.popup.iconFont.family
        popupIconFont.weight: theme.popup.iconFont.weight
        popupIconFont.variableAxes: theme.popup.iconFont.variableAxes
        property int popupIconSize: 14
        property string copyIcon: "\ue8c8"
        property string deleteIcon: "\ue74d"
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: calcWidget.theme
    }

    readonly property string edge: bar.edge
    readonly property string stateFile: dataFolder.file("history.json")
    property string lastResult: ""
    property string lastError: ""
    property var history: []

    function formatNumber(val: real): string {
        if (!isFinite(val))
            return "Error"
        const places = Math.max(0, Math.min(12, settings.decimalPlaces))
        const fixed = val.toFixed(places)
        if (fixed.indexOf(".") === -1)
            return fixed
        return fixed.replace(/\.?0+$/, "")
    }

    // Safe recursive-descent math parser supporting + - * / ^ % ( ),
    // functions: sqrt, sin, cos, tan, log, ln, abs, and constants: pi, e.
    function evaluateExpression(raw: string): var {
        const src = String(raw || "").trim()
        if (src === "")
            return { ok: false, value: NaN, formatted: "", error: "" }

        let pos = 0

        function skipSpaces() {
            while (pos < src.length && /\s/.test(src.charAt(pos)))
                pos++
        }

        function peek(): string {
            skipSpaces()
            return pos < src.length ? src.charAt(pos) : ""
        }

        function consume(): string {
            skipSpaces()
            return src.charAt(pos++)
        }

        function parseNumber(): real {
            skipSpaces()
            const start = pos
            let hasDot = false
            while (pos < src.length) {
                const ch = src.charAt(pos)
                if (ch >= "0" && ch <= "9") {
                    pos++
                } else if (ch === "." && !hasDot) {
                    hasDot = true
                    pos++
                } else {
                    break
                }
            }
            if (pos === start)
                throw new Error(qsTr("Expected number"))
            const num = parseFloat(src.slice(start, pos))
            if (!isFinite(num))
                throw new Error(qsTr("Invalid number"))
            return num
        }

        function parseIdent(): string {
            skipSpaces()
            const start = pos
            while (pos < src.length) {
                const ch = src.charAt(pos)
                if ((ch >= "a" && ch <= "z") || (ch >= "A" && ch <= "Z"))
                    pos++
                else
                    break
            }
            return src.slice(start, pos).toLowerCase()
        }

        function toAngle(v: real): real {
            return calcWidget.settings.useDegrees ? (v * Math.PI / 180) : v
        }

        function parsePrimary(): real {
            const ch = peek()
            if (ch === "(") {
                consume()
                const val = parseExpr()
                if (peek() !== ")")
                    throw new Error(qsTr("Missing ')'"))
                consume()
                return val
            }
            if ((ch >= "0" && ch <= "9") || ch === ".")
                return parseNumber()
            if ((ch >= "a" && ch <= "z") || (ch >= "A" && ch <= "Z")) {
                const name = parseIdent()
                if (name === "pi")
                    return Math.PI
                if (name === "e")
                    return Math.E
                if (peek() !== "(")
                    throw new Error(qsTr("Unknown symbol: %1").arg(name))
                consume()
                const arg = parseExpr()
                if (peek() !== ")")
                    throw new Error(qsTr("Missing ')'"))
                consume()
                if (name === "sqrt")
                    return Math.sqrt(arg)
                if (name === "sin")
                    return Math.sin(toAngle(arg))
                if (name === "cos")
                    return Math.cos(toAngle(arg))
                if (name === "tan")
                    return Math.tan(toAngle(arg))
                if (name === "log")
                    return Math.log(arg) / Math.LN10
                if (name === "ln")
                    return Math.log(arg)
                if (name === "abs")
                    return Math.abs(arg)
                throw new Error(qsTr("Unknown function: %1").arg(name))
            }
            throw new Error(qsTr("Unexpected token"))
        }

        function parseUnary(): real {
            const ch = peek()
            if (ch === "+") {
                consume()
                return parseUnary()
            }
            if (ch === "-") {
                consume()
                return -parseUnary()
            }
            return parsePower()
        }

        function parsePower(): real {
            const base = parsePrimary()
            if (peek() === "^") {
                consume()
                const exp = parseUnary()
                return Math.pow(base, exp)
            }
            return base
        }

        function parseTerm(): real {
            let left = parseUnary()
            while (true) {
                const ch = peek()
                if (ch === "*") {
                    consume()
                    left = left * parseUnary()
                } else if (ch === "/") {
                    consume()
                    const rhs = parseUnary()
                    if (rhs === 0)
                        throw new Error(qsTr("Division by zero"))
                    left = left / rhs
                } else if (ch === "%") {
                    consume()
                    const rhs = parseUnary()
                    if (rhs === 0)
                        throw new Error(qsTr("Modulo by zero"))
                    left = left % rhs
                } else {
                    break
                }
            }
            return left
        }

        function parseExpr(): real {
            let left = parseTerm()
            while (true) {
                const ch = peek()
                if (ch === "+") {
                    consume()
                    left = left + parseTerm()
                } else if (ch === "-") {
                    consume()
                    left = left - parseTerm()
                } else {
                    break
                }
            }
            return left
        }

        try {
            const result = parseExpr()
            skipSpaces()
            if (pos < src.length)
                throw new Error(qsTr("Unexpected trailing input"))
            if (!isFinite(result))
                throw new Error(qsTr("Result is not finite"))
            return { ok: true, value: result, formatted: formatNumber(result), error: "" }
        } catch (err) {
            return { ok: false, value: NaN, formatted: "", error: String(err.message || err) }
        }
    }

    function evaluate(expr: string): string {
        const res = evaluateExpression(expr)
        return res.ok ? res.formatted : ""
    }

    function copyText(value: string) {
        if (!value)
            return
        clipboardHelper.text = value
        clipboardHelper.selectAll()
        clipboardHelper.copy()
    }

    function saveHistory() {
        if (stateFile !== "")
            FileStore.write(stateFile, JSON.stringify(history))
    }

    function loadHistory() {
        if (stateFile === "")
            return
        const raw = FileStore.read(stateFile)
        if (!raw)
            return
        try {
            const parsed = JSON.parse(raw)
            if (Array.isArray(parsed))
                history = parsed.slice(0, Math.max(1, settings.maxHistory))
        } catch (_err) {
            history = []
        }
    }

    function commitExpression(expr: string) {
        const trimmed = String(expr || "").trim()
        if (trimmed === "")
            return
        const res = evaluateExpression(trimmed)
        if (!res.ok) {
            lastError = res.error
            lastResult = ""
            return
        }
        lastError = ""
        lastResult = res.formatted
        const next = [{ expr: trimmed, result: res.formatted }].concat(
            history.filter(item => item.expr !== trimmed)
        )
        history = next.slice(0, Math.max(1, settings.maxHistory))
        saveHistory()
        if (settings.autoCopyResult)
            copyText(res.formatted)
    }

    function clearHistory() {
        history = []
        saveHistory()
    }

    function placePopup() {
        popup.place(calcWidget, edge, settings.popupGap, settings.popupAlignment)
    }

    function togglePopup() {
        if (popup.visible) {
            popup.close()
            return
        }
        placePopup()
        popup.open()
        exprInput.forceActiveFocus()
    }

    implicitWidth: barRow.implicitWidth
    implicitHeight: barRow.implicitHeight
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Quick Calculator")
    Accessible.onPressAction: togglePopup()
    Keys.onReturnPressed: togglePopup()
    Keys.onSpacePressed: togglePopup()
    Component.onCompleted: loadHistory()
    Component.onDestruction: popup.hide()

    DataFolder {
        id: dataFolder
    }

    TextInput {
        id: clipboardHelper
        visible: false
    }

    Hotkey {
        keys: calcWidget.settings.hotkey
        onActivated: calcWidget.togglePopup()
    }

    Connections {
        target: calcWidget.Window.window
        function onVisibleChanged() {
            if (!calcWidget.Window.window?.visible)
                popup.hide()
        }
        function onXChanged() { if (popup.visible) calcWidget.placePopup() }
        function onYChanged() { if (popup.visible) calcWidget.placePopup() }
    }

    Row {
        id: barRow
        x: Math.max(0, Math.round((parent.width - width) / 2))
        height: parent.height
        spacing: 6

        Text {
            objectName: "icon"
            anchors.verticalCenter: parent.verticalCenter
            visible: calcWidget.settings.icon !== ""
            text: calcWidget.settings.icon
            textFormat: Text.PlainText
            color: calcWidget.settings.textColor
            font.family: calcWidget.settings.iconFont.family
            font.weight: calcWidget.settings.iconFont.weight
            font.variableAxes: calcWidget.settings.iconFont.variableAxes
            font.pixelSize: calcWidget.settings.iconSize
        }

        Label {
            objectName: "label"
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== "" && !calcWidget.bar.vertical
            text: calcWidget.lastResult !== "" ? calcWidget.lastResult : qsTr("Calc")
            textFormat: Text.PlainText
            color: calcWidget.lastResult !== "" ? calcWidget.settings.resultColor : calcWidget.settings.textColor
            font: calcWidget.settings.font
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: calcWidget.togglePopup()
    }

    ToolTip {
        objectName: "tooltip"
        popupType: Popup.Window
        visible: calcWidget.settings.tooltip && area.containsMouse && !popup.visible
        delay: 400
        text: calcWidget.lastResult !== ""
            ? qsTr("Last result: %1").arg(calcWidget.lastResult)
            : qsTr("Quick Calculator")
        x: calcWidget.edge === "left" ? calcWidget.width + 6
            : calcWidget.edge === "right" ? -implicitWidth - 6 : (calcWidget.width - implicitWidth) / 2
        y: calcWidget.bar.vertical ? (calcWidget.height - implicitHeight) / 2
            : calcWidget.edge === "bottom" ? -implicitHeight - 6 : calcWidget.height + 6
    }

    BackdropPopup {
        id: popup

        property real reveal: 0

        objectName: "popup"
        title: qsTr("Quick Calculator")
        anchor: calcWidget
        font: calcWidget.settings.popupFont
        theme: calcWidget.theme
        backdropItem: panel
        width: Math.min(Math.max(260, calcWidget.settings.popupWidth), calcWidget.Screen.width - 32)
        height: Math.min(popupContent.implicitHeight, calcWidget.Screen.desktopAvailableHeight - 40)
        enter: NumberAnimation { target: popup; property: "reveal"; to: 1; duration: calcWidget.settings.popupOpenDuration; easing.type: Easing.OutCubic }
        exit: NumberAnimation { target: popup; property: "reveal"; to: 0; duration: calcWidget.settings.popupCloseDuration; easing.type: Easing.InCubic }
        onVisibleChanged: {
            if (!visible)
                reveal = 0
        }
        onHeightChanged: { if (visible) calcWidget.placePopup() }
        onWidthChanged: { if (visible) calcWidget.placePopup() }

        Rectangle {
            id: panel
            anchors.fill: parent
            radius: calcWidget.settings.popupRadius
            color: calcWidget.settings.popupColor
            border.width: 1
            border.color: calcWidget.settings.popupBorderColor
            opacity: popup.reveal
            scale: 0.85 + popup.reveal * 0.15
            transformOrigin: calcWidget.edge === "bottom" ? Item.Bottom : calcWidget.edge === "left" ? Item.Left
                : calcWidget.edge === "right" ? Item.Right : Item.Top
            clip: true

            ColumnLayout {
                id: popupContent
                width: parent.width
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 14
                    Layout.rightMargin: 10
                    Layout.topMargin: 12
                    Layout.bottomMargin: 8

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Calculator")
                        textFormat: Text.PlainText
                        color: calcWidget.settings.popupTextColor
                        font: calcWidget.settings.popupTitleFont
                    }

                    Text {
                        text: calcWidget.settings.useDegrees ? "DEG" : "RAD"
                        textFormat: Text.PlainText
                        color: calcWidget.settings.popupSecondaryTextColor
                        font: calcWidget.settings.popupSmallFont
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: calcWidget.settings.popupDividerColor
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: 12
                    spacing: 8

                    TextField {
                        id: exprInput
                        objectName: "exprInput"
                        Layout.fillWidth: true
                        placeholderText: qsTr("e.g. 2*(3+4), sqrt(16), sin(30)")
                        font: calcWidget.settings.popupFont
                        color: calcWidget.settings.popupTextColor
                        onTextChanged: {
                            const live = calcWidget.evaluateExpression(text)
                            if (live.ok) {
                                calcWidget.lastResult = live.formatted
                                calcWidget.lastError = ""
                            } else if (text.trim() === "") {
                                calcWidget.lastError = ""
                            } else {
                                calcWidget.lastError = live.error
                            }
                        }
                        onAccepted: calcWidget.commitExpression(text)
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Text {
                            objectName: "resultText"
                            Layout.fillWidth: true
                            text: calcWidget.lastError !== ""
                                ? calcWidget.lastError
                                : (calcWidget.lastResult !== "" ? "= " + calcWidget.lastResult : qsTr("Type an expression"))
                            textFormat: Text.PlainText
                            color: calcWidget.lastError !== ""
                                ? calcWidget.settings.errorColor
                                : (calcWidget.lastResult !== "" ? calcWidget.settings.resultColor : calcWidget.settings.popupSecondaryTextColor)
                            font: calcWidget.settings.popupFont
                            elide: Text.ElideRight
                        }

                        AbstractButton {
                            implicitWidth: 26
                            implicitHeight: 26
                            visible: calcWidget.lastResult !== ""
                            hoverEnabled: true
                            leftPadding: 0
                            rightPadding: 0
                            topPadding: 0
                            bottomPadding: 0
                            onClicked: calcWidget.copyText(calcWidget.lastResult)
                            contentItem: Text {
                                text: calcWidget.settings.copyIcon
                                textFormat: Text.PlainText
                                color: calcWidget.settings.popupTextColor
                                font.family: calcWidget.settings.popupIconFont.family
                                font.weight: calcWidget.settings.popupIconFont.weight
                                font.variableAxes: calcWidget.settings.popupIconFont.variableAxes
                                font.pixelSize: calcWidget.settings.popupIconSize
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                radius: 4
                                color: parent.hovered ? calcWidget.settings.popupHoverColor : "transparent"
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: calcWidget.settings.showHistory && calcWidget.history.length > 0

                        Text {
                            Layout.fillWidth: true
                            text: qsTr("History")
                            textFormat: Text.PlainText
                            color: calcWidget.settings.popupSecondaryTextColor
                            font: calcWidget.settings.popupSmallFont
                        }

                        AbstractButton {
                            implicitWidth: 24
                            implicitHeight: 24
                            hoverEnabled: true
                            leftPadding: 0
                            rightPadding: 0
                            topPadding: 0
                            bottomPadding: 0
                            onClicked: calcWidget.clearHistory()
                            contentItem: Text {
                                text: calcWidget.settings.deleteIcon
                                textFormat: Text.PlainText
                                color: calcWidget.settings.popupSecondaryTextColor
                                font.family: calcWidget.settings.popupIconFont.family
                                font.weight: calcWidget.settings.popupIconFont.weight
                                font.variableAxes: calcWidget.settings.popupIconFont.variableAxes
                                font.pixelSize: 12
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                radius: 4
                                color: parent.hovered ? calcWidget.settings.popupHoverColor : "transparent"
                            }
                        }
                    }

                    ListView {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(contentHeight, 180)
                        visible: calcWidget.settings.showHistory && calcWidget.history.length > 0
                        clip: true
                        reuseItems: true
                        model: calcWidget.history
                        delegate: ItemDelegate {
                            id: historyRow
                            required property var modelData
                            width: ListView.view.width
                            leftPadding: 8
                            rightPadding: 8
                            topPadding: 4
                            bottomPadding: 4
                            onClicked: calcWidget.copyText(String(historyRow.modelData.result))
                            background: Rectangle {
                                radius: 4
                                color: historyRow.hovered ? calcWidget.settings.popupHoverColor : "transparent"
                            }
                            contentItem: RowLayout {
                                spacing: 8
                                Text {
                                    Layout.fillWidth: true
                                    text: String(historyRow.modelData.expr)
                                    textFormat: Text.PlainText
                                    color: calcWidget.settings.popupSecondaryTextColor
                                    font: calcWidget.settings.popupSmallFont
                                    elide: Text.ElideRight
                                }
                                Text {
                                    text: String(historyRow.modelData.result)
                                    textFormat: Text.PlainText
                                    color: calcWidget.settings.resultColor
                                    font: calcWidget.settings.popupFont
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
