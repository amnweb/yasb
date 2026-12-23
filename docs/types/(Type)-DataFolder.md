# DataFolder

`import Yasb.Common` · inherits [QtObject](https://doc.qt.io/qt-6/qml-qtqml-qtobject.html)

A folder of the widget's own for the files it keeps, in `%LOCALAPPDATA%\YASB\data` and named after the widget's
folder. Read and write the files with [FileStore](./(Type)-FileStore).

Guide: [Writing widgets](./Writing-Widgets#keep-data-in-a-file)

## Example

A notes widget that keeps its notes in `%LOCALAPPDATA%\YASB\data\amnweb.notes\notes.json`:

```qml
// %USERPROFILE%\.config\yasb\widgets\amnweb.notes\Notes.qml
import QtQuick
import Yasb
import Yasb.Common

Item {
    property var notes: JSON.parse(FileStore.read(dataFolder.file("notes.json")) || "[]")

    function save() {
        FileStore.write(dataFolder.file("notes.json"), JSON.stringify(notes, null, 2))
    }

    DataFolder {
        id: dataFolder
    }
}
```

A widget can keep as many files as it needs in the same folder, such as `dataFolder.file("history.csv")`, or
`dataFolder.file("cache/icons.json")` in a folder of its own.

## In a singleton

A singleton whose root is a `QtObject` can't hold other objects, so put the DataFolder in a property:

```qml
// %USERPROFILE%\.config\yasb\widgets\amnweb.notes\NotesStore.qml
pragma Singleton
import QtQml
import Yasb
import Yasb.Common

QtObject {
    readonly property DataFolder dataFolder: DataFolder {}
    property var notes: JSON.parse(FileStore.read(dataFolder.file("notes.json")) || "[]")
}
```

## Which folder

The folder is named after the widget's folder under `widgets`, `themes` or `layouts` in your config folder. Every file
of the widget gets the same one, also files in a subfolder such as `widgets\amnweb.notes\parts\Editor.qml`.

| Widget | Data folder |
|---|---|
| An addon, `widgets\amnweb.notes` | `data\amnweb.notes` |
| Your own widget, `widgets\Clicks` | `data\Clicks` |
| A widget of a config you installed, `widgets\FrameNotes` | `data\ashbornxs.yasbelestia\FrameNotes` |

A folder with a dot in its name is an addon, and keeps its own data folder also in a config you installed. Every other
widget of an installed config keeps its data under the config's id, so two configs with a widget of the same name don't
share it. A layout or theme file that isn't in a folder of its own gets the config's folder,
`data\ashbornxs.yasbelestia`, in an installed config, and none in your own config.

The data folder stays when an addon updates, while the addon's own folder is replaced, so don't keep data beside the
widget. Removing the addon leaves its data folder too, and `yasbc reset` deletes it with everything else in
`%LOCALAPPDATA%\YASB`.

yasb-addons doesn't accept an addon that saves a file anywhere other than its data folder.

A DataFolder in a file outside those folders, or in a loose layout or theme file of your own config, has no folder:
`file()` returns `""` and logs a warning.

## In a .js file

A `.js` file can't declare a DataFolder. Declare it in the `.qml` file and pass it to the function that needs it:

```js
// notes.js
.pragma library
.import Yasb 1.0 as Yasb

function load(dataFolder) {
    return JSON.parse(Yasb.FileStore.read(dataFolder.file("notes.json")) || "[]")
}
```

```qml
// Notes.qml, after import "notes.js" as Notes
property var notes: Notes.load(dataFolder)
```

A `.js` file without `.pragma library` can also use the DataFolder by its id.

## DataFolder

### Functions

#### file(name: string) : string

The full path of the file `name` in the folder, such as `state.json`, or `cache/icons.json` in a folder of its own. The
file doesn't need to exist yet: [FileStore](./(Type)-FileStore)'s `write()` creates it and its folders.

`""` for an empty name, a full path such as `C:\notes.json`, or a name with `..` that would leave the folder, which is
logged.

DataFolder has no properties or signals.

## Used by

No YASB widget uses it.
