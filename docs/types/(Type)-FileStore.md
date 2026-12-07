# FileStore

`import Yasb` · a singleton: use it by its name, without creating it

Reads and writes text files.

Guide: [Writing widgets](./Writing-Widgets#keep-data-in-a-file)

## Example

A counter that remembers how often you clicked it, in its [DataFolder](./(Type)-DataFolder),
`%LOCALAPPDATA%\YASB\data\Clicks\clicks.json`:

```qml
// %USERPROFILE%\.config\yasb\widgets\Clicks\Clicks.qml
import QtQuick
import QtQuick.Controls
import Yasb
import Yasb.Bar
import Yasb.Common

Item {
    id: root

    required property BarBase bar
    readonly property string file: dataFolder.file("clicks.json")
    property int clicks: JSON.parse(FileStore.read(file) || "{}").clicks ?? 0

    implicitWidth: label.implicitWidth
    implicitHeight: label.implicitHeight

    DataFolder {
        id: dataFolder
    }

    Label {
        id: label

        anchors.verticalCenter: parent.verticalCenter
        text: `Clicked ${root.clicks} times`
    }

    MouseArea {
        anchors.fill: parent
        onClicked: {
            root.clicks++
            FileStore.write(root.file, JSON.stringify({ clicks: root.clicks }, null, 2))
        }
    }
}
```

## Paths

Each function takes a path in any of these forms:

- A Windows path, such as `D:\\Sync\\data.txt`. In a QML string, write each backslash twice, or use `/`.
- A file URL, such as `Qt.resolvedUrl("data.json")` for a file beside the widget.
- `%NAME%` for an environment variable, such as `%LOCALAPPDATA%` or a variable from YASB's `.env` file, and `~` for
  your user folder.
- A relative path, which is relative to your config folder: `data\\list.csv` is
  `%USERPROFILE%\.config\yasb\data\list.csv`.

An addon's folder is replaced when the addon updates, so keep the data a widget writes in its
[DataFolder](./(Type)-DataFolder), not beside the widget.

## Reading and writing

Each function reads or writes the file at once and returns when it's done, so keep it to small files such as settings
or lists. A widget that writes as you type should wait until typing stops, with a `Timer`.

A write goes to a temporary file first, which then replaces the file, so a crash or a full disk never leaves half a
file. Text is read and written as UTF-8. Line ends are kept as they are.

FileStore can read and write any file your Windows account can, like [Process](./(Service)-Process).

## FileStore

### Functions

#### read(path: string) : string

The file's text. `""` when the file doesn't exist, or can't be read, which is logged.

#### write(path: string, text: string) : bool

Writes `text` to the file, replacing what it held, and creates its folder if needed. `false` when it can't be
written, which is logged.

#### exists(path: string) : bool

`true` when the path is a file.

#### resolve(path: string) : string

The full Windows path a path stands for, after its variables are replaced, such as to show the user where their data
is. `""` for an empty path.

#### dataPath(folder: DataFolder, name: string) : string

What [DataFolder](./(Type)-DataFolder)'s `file()` returns. Use `file()` instead.

FileStore has no properties or signals.

## Used by

No YASB widget uses it.
