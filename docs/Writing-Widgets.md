# Writing widgets

A widget is a QML file in your config folder. YASB's Python services provide the data, such as CPU usage or what's
playing, and the widget decides how to display it. This page builds one widget step by step: a CPU meter that warns when
the CPU is busy and opens a popup with the busiest processes. Each step shows the whole file.

You'll need some basic QML. Qt's [QML introduction](https://doc.qt.io/qt-6/qmlfirststeps.html) covers everything this
page uses, and all of [Qt Quick's types](https://doc.qt.io/qt-6/qtquick-qmlmodule.html) are available to widgets.

## A widget on the bar

A widget is a folder in `widgets` with a QML file of the same name in it. Make
`widgets\CpuLoad\CpuLoad.qml` in your config folder:

```qml
// %USERPROFILE%\.config\yasb\widgets\CpuLoad\CpuLoad.qml
import QtQuick
import QtQuick.Controls
import Yasb.Bar

Item {
    // Set by YASB to the bar the widget is in
    required property BarBase bar

    implicitWidth: label.implicitWidth
    implicitHeight: label.implicitHeight

    Label {
        id: label

        anchors.verticalCenter: parent.verticalCenter
        text: "Hello"
    }
}
```

Then put it on a bar in `config.yaml`:

```yaml
bars:
  yasb-bar:
    widgets:
      right:
        - CpuLoad
```

The bar now shows "Hello". YASB sizes the widget to the bar's height, or its width on a bar at the left or right, and
`implicitWidth` tells it how much space the widget needs along the bar. A `Label` uses the theme's bar font by default.
The bar reloads the file every time you save it. If the file has an error, an alert shows it and the
bar keeps the previous version.

## Data from a service

Each service is a QML type from `import Yasb`. [CpuMonitor](./(Service)-Cpu) reads the CPU usage. The widget
creates one and shows its `data`:

```qml
// %USERPROFILE%\.config\yasb\widgets\CpuLoad\CpuLoad.qml
import QtQuick
import QtQuick.Controls
import Yasb
import Yasb.Bar

Item {
    id: root

    required property BarBase bar

    implicitWidth: label.implicitWidth
    implicitHeight: label.implicitHeight

    CpuMonitor {
        id: monitor

        updateInterval: 2000
    }

    Label {
        id: label

        anchors.verticalCenter: parent.verticalCenter
        text: `CPU ${monitor.data.percent.total.toFixed(0)}%`
        color: root.bar.theme.colors.text
    }
}
```

The label updates whenever `monitor.data` changes. `root.bar.theme` is the bar's [Theme](./(Type)-Theme), so the text
uses the theme's color and follows it between light and dark mode.

## Options

The built-in widgets declare all their options at the top, in a `component Settings`, each with its default value.
Defaults bound to the theme stay in sync with it, and anyone who opens the file can see right away what's configurable.
The widget creates one `Settings` and reads its options from `settings`:

```qml
// %USERPROFILE%\.config\yasb\widgets\CpuLoad\CpuLoad.qml
import QtQuick
import QtQuick.Controls
import Yasb
import Yasb.Bar
import Yasb.Themes

Item {
    id: root

    component Settings: QtObject {
        required property Theme theme

        // Milliseconds between two readings
        property int updateInterval: 2000
        // The usage, in percent, from which the text turns to warnColor
        property real warnAt: 90
        property color textColor: theme.colors.text
        property color warnColor: theme.colors.critical
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: root.theme
    }
    readonly property real usage: monitor.data.percent.total

    implicitWidth: label.implicitWidth
    implicitHeight: label.implicitHeight

    CpuMonitor {
        id: monitor

        updateInterval: root.settings.updateInterval
    }

    Label {
        id: label

        anchors.verticalCenter: parent.verticalCenter
        text: `CPU ${root.usage.toFixed(0)}%`
        color: root.usage >= root.settings.warnAt ? root.settings.warnColor : root.settings.textColor
    }
}
```

## A popup, a hotkey and a toast

The finished widget adds three things:

- A [BackdropPopup](./(Type)-BackdropPopup) opens on a click. It's a separate window that the widget positions next to
  itself. It closes on Escape or when you click elsewhere, and its background is blurred when the bar has
  `backdrop: true`.
- A [Process](./(Service)-Process) runs a PowerShell command when the popup opens, and the popup shows its output: the
  five processes that have used the most CPU time.
- A [Hotkey](./(Type)-Hotkey) opens the popup from the keyboard, and [Notifier](./(Type)-Notifier) shows a Windows toast
  when the CPU gets busy.

```qml
// %USERPROFILE%\.config\yasb\widgets\CpuLoad\CpuLoad.qml
import QtQuick
import QtQuick.Controls
import Yasb
import Yasb.Bar
import Yasb.Common
import Yasb.Themes

Item {
    id: root

    component Settings: QtObject {
        required property Theme theme

        // Milliseconds between two readings
        property int updateInterval: 2000
        // The usage, in percent, from which the text turns to warnColor and a toast shows
        property real warnAt: 90
        // Keys that open the popup, such as "alt+shift+l"; "" for none
        property string hotkey: ""
        property color textColor: theme.colors.text
        property color warnColor: theme.colors.critical
        // The popup: the theme's, unless set here
        property int popupWidth: 240
        property color popupColor: theme.popup.background
        property color popupBorderColor: theme.popup.border
        property real popupRadius: theme.popup.radius
        property real popupGap: theme.popup.gap
        property font popupFont
        popupFont.family: theme.popup.font.family
        popupFont.pixelSize: 13
    }

    required property BarBase bar
    readonly property Theme theme: bar.theme
    readonly property Settings settings: Settings {
        theme: root.theme
    }
    readonly property real usage: monitor.data.percent.total
    readonly property bool busy: usage >= settings.warnAt

    function togglePopup() {
        if (popup.visible) {
            popup.close()
            return
        }
        popup.place(root, bar.edge, settings.popupGap, "center")
        busiest.run()
        popup.open()
    }

    implicitWidth: label.implicitWidth
    implicitHeight: label.implicitHeight

    onBusyChanged: {
        if (busy)
            Notifier.toast("CPU", `The CPU is at ${usage.toFixed(0)}%`)
    }

    // The popup is a separate window, so hide it when the widget is destroyed
    Component.onDestruction: popup.hide()

    CpuMonitor {
        id: monitor

        updateInterval: root.settings.updateInterval
    }

    Process {
        id: busiest

        command: ["powershell", "-NoProfile", "-Command",
            "Get-Process | Sort-Object CPU -Descending | Select-Object -First 5 -ExpandProperty ProcessName"]
    }

    Hotkey {
        keys: root.settings.hotkey
        onActivated: root.togglePopup()
    }

    Label {
        id: label

        anchors.verticalCenter: parent.verticalCenter
        text: `CPU ${root.usage.toFixed(0)}%`
        color: root.busy ? root.settings.warnColor : root.settings.textColor
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: root.togglePopup()
    }

    BackdropPopup {
        id: popup

        width: root.settings.popupWidth
        height: list.implicitHeight + 24
        anchor: root
        theme: root.theme
        font: root.settings.popupFont
        backdropItem: surface

        Rectangle {
            id: surface

            anchors.fill: parent
            radius: root.settings.popupRadius
            color: root.settings.popupColor
            border.width: 1
            border.color: root.settings.popupBorderColor

            Label {
                id: list

                x: 12
                y: 12
                width: parent.width - 24
                wrapMode: Text.Wrap
                text: busiest.running ? "Loading..." : busiest.error || busiest.output.trim()
            }
        }
    }
}
```

Because the popup's `anchor` is the widget, clicking the widget again closes the popup instead of opening it a second
time. `backdropItem` is the item the blur follows, including its rounded corners. Each `Label` in the popup uses the
popup's `font` and gets its text color from the theme.

## Left and right bars

`bar.vertical` is `true` when the bar is on the left or right edge of the screen. There is little room for text there, so
YASB's widgets show only their icon:

```qml
Row {
    spacing: 6

    Label {
        anchors.verticalCenter: parent.verticalCenter
        text: "\uEEA1"
        font: root.bar.theme.bar.iconFont
    }

    Label {
        anchors.verticalCenter: parent.verticalCenter
        visible: !root.bar.vertical
        text: `${root.usage.toFixed(0)}%`
    }
}
```

On these bars, `implicitHeight` is the space the widget needs along the bar.

## Keep a token out of the file

A widget that calls an API often needs a key or a token. Put it in the `.env` file in your config folder, one
`NAME=value` per line:

```text
IPINFO_TOKEN=your-token
```

Read it with [Environment](./(Type)-Environment), and the widget file stays safe to share. This widget shows your
country, fetched every ten minutes while the widget is visible:

```qml
// %USERPROFILE%\.config\yasb\widgets\Country\Country.qml
import QtQuick
import QtQuick.Controls
import Yasb
import Yasb.Bar

Item {
    id: root

    required property BarBase bar

    implicitWidth: label.implicitWidth
    implicitHeight: label.implicitHeight

    Process {
        id: ip

        command: ["curl.exe", "-s", "-H", `Authorization: Bearer ${Environment.value("IPINFO_TOKEN")}`,
            "https://api.ipinfo.io/lite/me"]
        format: "json"
        interval: 600000
        active: root.visible
    }

    Label {
        id: label

        anchors.verticalCenter: parent.verticalCenter
        text: ip.data?.country ?? (ip.error ? "offline" : "...")
        color: root.bar.theme.colors.text
    }
}
```

YASB reads `.env` when it starts, so reload YASB after you change it.

## Files beside the widget

A widget's folder can hold more files, such as icons or sounds. `Qt.resolvedUrl()` resolves paths relative to the widget
file: `Image { source: Qt.resolvedUrl("icon.svg") }`, or `Notifier.playSound(Qt.resolvedUrl("ding.wav"))`.

## Keep data in a file

[FileStore](./(Type)-FileStore) reads and writes text files, so a widget can keep its own data. A
[DataFolder](./(Type)-DataFolder), from `import Yasb.Common`, gives the widget a folder of its own for them, in
`%LOCALAPPDATA%\YASB\data` and named after the widget's folder. This one keeps an object as JSON, read once when the
widget loads and written when the data changes:

```qml
readonly property string file: dataFolder.file("data.json")
property var saved: JSON.parse(FileStore.read(file) || "{}")

function save() {
    FileStore.write(file, JSON.stringify(saved, null, 2))
}

DataFolder {
    id: dataFolder
}
```

Don't keep the file in the widget's folder: an addon's folder is replaced when the addon updates, and its data folder
isn't. yasb-addons doesn't accept an addon that saves a file anywhere other than its data folder. When a widget is on
several bars, each bar has its own copy of it, so let one of them write, or keep the data in a
[singleton](#one-copy-for-every-bar) that every copy shares.

## One copy for every bar

Each bar has its own copy of a widget. To share data between them, such as a list the user edits, put it in a
singleton: a QML file created once, which every copy uses. YASB runs all bars in one QML engine, so all bars get the
same object.

Add the singleton file and a `qmldir` file to the widget's folder:

```text
widgets\Counter\Counter.qml
widgets\Counter\CounterStore.qml
widgets\Counter\qmldir
```

```text
singleton CounterStore 1.0 CounterStore.qml
Counter 1.0 Counter.qml
```

```qml
// CounterStore.qml
pragma Singleton
import QtQuick

QtObject {
    property int clicks: 0
}
```

The widget uses it by its name, without an import: `CounterStore.clicks++` on one bar changes it on every bar.

YASB doesn't load a singleton again when you save it. Restart YASB after you change it.

## A settings panel

When you add a widget to the bar or move the bar to another edge, YASB closes its bars and builds them again. A window
inside a widget closes with them. To keep a settings panel or a welcome window open, put it in a
[singleton](#one-copy-for-every-bar) too.

The settings are your widget's own and have nothing to do with `config.yaml`: you choose their names and values.

This widget greets you. Its panel opens by itself the first time, and after that when you click the widget:

```text
widgets\Greeting\Greeting.qml
widgets\Greeting\GreetingPanel.qml
widgets\Greeting\GreetingStore.qml
widgets\Greeting\qmldir
```

```text
singleton GreetingPanel 1.0 GreetingPanel.qml
singleton GreetingStore 1.0 GreetingStore.qml
Greeting 1.0 Greeting.qml
```

The store has one property for each setting, with its default after `??`, and keeps them in the widget's data folder:

```qml
// GreetingStore.qml
pragma Singleton
import QtQuick
import Yasb
import Yasb.Common

QtObject {
    readonly property DataFolder dataFolder: DataFolder {}
    readonly property string file: dataFolder.file("settings.json")
    property var saved: JSON.parse(FileStore.read(file) || "{}")

    readonly property bool welcomed: saved.welcomed ?? false
    readonly property string greeting: saved.greeting ?? "Hello"
    readonly property bool showName: saved.showName ?? false
    readonly property int textSize: saved.textSize ?? 13
    readonly property color textColor: saved.textColor ?? "#4CC2FF"

    function set(name: string, value: var) {
        saved = Object.assign({}, saved, { [name]: value })
        FileStore.write(file, JSON.stringify(saved, null, 2))
    }
}
```

The panel is a [PopupWindow](./(Type)-PopupWindow), which has no Windows frame, so it draws its own:

```qml
// GreetingPanel.qml
pragma Singleton
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb.Common
import Yasb.Themes

PopupWindow {
    id: panel

    property color background
    property color border
    property color textColor

    // Opens the panel the first time the widget is on the bar
    function welcome(theme: Theme) {
        if (GreetingStore.welcomed)
            return
        GreetingStore.set("welcomed", true)
        open(theme)
    }

    function open(theme: Theme) {
        background = theme.colors.background
        border = theme.colors.border
        textColor = theme.colors.text
        if (!visible) {
            x = Screen.virtualX + (Screen.width - width) / 2
            y = Screen.virtualY + (Screen.height - height) / 2
        }
        show()
        requestActivate()
    }

    width: 340
    height: 300
    palette.windowText: textColor

    Connections {
        target: Application

        function onAboutToQuit() {
            panel.close()
        }
    }

    Loader {
        anchors.fill: parent
        active: panel.visible
        sourceComponent: Rectangle {
            radius: 8
            color: panel.background
            border.color: panel.border

            // Drag the panel anywhere to move it
            DragHandler {
                target: null
                onActiveChanged: if (active) panel.startSystemMove()
            }

            GridLayout {
                anchors.centerIn: parent
                columns: 2
                columnSpacing: 24
                rowSpacing: 12

                Label { text: "Greeting" }
                TextField {
                    text: GreetingStore.greeting
                    onTextEdited: GreetingStore.set("greeting", text)
                }

                Label { text: "Show your name" }
                Switch {
                    checked: GreetingStore.showName
                    onToggled: GreetingStore.set("showName", checked)
                }

                Label { text: "Text size" }
                SpinBox {
                    from: 10
                    to: 20
                    value: GreetingStore.textSize
                    onValueModified: GreetingStore.set("textSize", value)
                }

                Label { text: "Text color" }
                Row {
                    spacing: 8

                    Repeater {
                        model: ["#4CC2FF", "#6CCB5F", "#FF99A4"]

                        Rectangle {
                            required property string modelData

                            width: 24
                            height: 24
                            radius: 12
                            color: modelData
                            border.width: Qt.colorEqual(color, GreetingStore.textColor) ? 2 : 0
                            border.color: panel.textColor

                            TapHandler {
                                onTapped: GreetingStore.set("textColor", parent.modelData)
                            }
                        }
                    }
                }

                Button {
                    Layout.columnSpan: 2
                    Layout.alignment: Qt.AlignHCenter
                    text: "Done"
                    onClicked: panel.close()
                }
            }
        }
    }
}
```

The widget opens the panel and shows what the store has:

```qml
// Greeting.qml
import QtQuick
import QtQuick.Controls
import Yasb
import Yasb.Bar

Label {
    id: root

    required property BarBase bar

    text: GreetingStore.greeting + (GreetingStore.showName ? `, ${Environment.value("USERNAME")}` : "")
    color: GreetingStore.textColor
    font.pixelSize: GreetingStore.textSize
    verticalAlignment: Text.AlignVCenter

    Component.onCompleted: GreetingPanel.welcome(bar.theme)

    MouseArea {
        anchors.fill: parent
        onClicked: GreetingPanel.open(root.bar.theme)
    }
}
```

The panel doesn't need its own button on the bar. Any file in the widget's folder can open it, for example from a
context menu or a button in another popup:

```qml
MenuItem {
    text: "Settings"
    onTriggered: GreetingPanel.open(root.bar.theme)
}
```

### Change other widgets from the panel

A panel can change YASB's own widgets too, when a service keeps the setting. This sets the place of YASB's Weather
widget, which follows without any change to its file. Add `import Yasb` to `GreetingPanel.qml`, raise the panel's
`height` to 460, and put this above the Done button:

```qml
WeatherForecast { id: weather }

Label { text: "Weather location" }
TextField {
    id: field

    placeholderText: weather.location.name ?? "Search for a city"
    onTextChanged: weather.search(text)
}

ListView {
    Layout.columnSpan: 2
    Layout.fillWidth: true
    Layout.preferredHeight: 120
    clip: true
    model: weather.searchResults
    delegate: ItemDelegate {
        required property var modelData

        width: ListView.view.width
        text: `${modelData.name}, ${modelData.region}`
        onClicked: {
            weather.setLocation(modelData)
            field.clear()
        }
    }
}
```

The panel and the Weather widget share the place because both use the default `locationId`.
[Weather](./(Service)-Weather) has more about places. A value written in a widget's QML file, such as an icon size,
can't be changed this way.

### Keep in mind

- **Copy what you need from the bar.** The bar and its theme are deleted when YASB builds the bars again, so the panel
  copies the colours and doesn't keep `bar` or `theme`.
- **Load the content only while the panel is open.** The `Loader` removes it when the panel closes, and the panel closes
  when YASB quits. Without this, the controls can fill `yasb.log` with errors when you reload YASB with the panel open.

## What a widget can use

- **Services**, from `import Yasb`: one type for each thing YASB reads, such as the CPU, the battery, the media playing
  or your windows. Each one has a page in the sidebar, under **Services**.
- **Utilities**, from `import Yasb`: [Process](./(Service)-Process) runs a program, [Hotkey](./(Type)-Hotkey) registers
  a global shortcut, [Notifier](./(Type)-Notifier) shows toasts and plays sounds,
  [Environment](./(Type)-Environment) reads environment variables, and [FileStore](./(Type)-FileStore) reads and
  writes files. [DataFolder](./(Type)-DataFolder), from `import Yasb.Common`, gives a widget a folder for the files it
  keeps.
- **Popups**, from `import Yasb.Common`: [BackdropPopup](./(Type)-BackdropPopup), a popup with a blurred background,
  [PopupWindow](./(Type)-PopupWindow) for complex popups that draw their own shape and motion, and
  [LoadingLine](./(Type)-LoadingLine), a loading indicator for popups.
- **The bar and its theme**, from `import Yasb.Bar` and `import Yasb.Themes`: the `bar` property is a
  [BarBase](./(Type)-BarBase), with its `edge`, `vertical` and `theme`.
- **Qt**: everything in Qt Quick, Qt Quick Controls, Qt Quick Layouts and Qt Quick Shapes.

YASB's own widgets are in `core\qml\Yasb\Widgets` in YASB's folder, or in
[YASB's repository](https://github.com/amnweb/yasb/tree/main/src/core/qml/Yasb/Widgets). Each one is a full example.

## Set up your code editor

Editors with QML support, such as VS Code, use `qmlls`, Qt's QML language server, to complete code and show errors as
you type. In VS Code, install the [Qt Qml](https://marketplace.visualstudio.com/items?itemName=TheQtCompany.qt-qml)
extension, it downloads `qmlls` for you.

`qmlls` reads where Qt's and YASB's QML types are from `.qmlls.ini` in your config folder, and `qmllint` from
`.qmllint.ini`. Without them every import shows as an error. The setup creates both. If they're missing, or you moved
YASB or your config folder, run:

```powershell
yasbc write-qml-ini
```

It overwrites both files.

## Share your widget

To let others install your widget with `yasbc addons install`, add a `manifest.json` and publish it as an addon.
[Addons](./Addons) explains how.
