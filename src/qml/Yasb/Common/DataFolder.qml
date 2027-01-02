import QtQml
import Yasb

// A folder in %LOCALAPPDATA%\YASB\data for the widget, theme or layout that uses this type
QtObject {
    id: root

    function file(name: string): string {
        return FileStore.dataPath(root, name)
    }
}
