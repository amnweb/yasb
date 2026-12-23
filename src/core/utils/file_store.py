import logging
import os
import re
from pathlib import Path, PureWindowsPath

from PyQt6.QtCore import QObject, QUrl, pyqtSlot
from PyQt6.QtQml import QQmlEngine

from core.utils.system import app_data_path
from core.widget_files import folder_manifest
from settings import DEFAULT_CONFIG_DIRECTORY

CONFIG_FOLDER = Path(DEFAULT_CONFIG_DIRECTORY)
# Data folders are named after the folders of these
ADDON_FOLDERS = tuple(CONFIG_FOLDER / name for name in ("widgets", "themes", "layouts"))
# login.name, as yasb-addons gives them
ADDON_ID = re.compile(r"[a-z0-9-]+\.[a-z][a-z0-9]*")


def _config_id() -> str | None:
    """The id of the installed config; None for your own config."""
    try:
        manifest = folder_manifest(CONFIG_FOLDER)
    except ValueError:
        return None
    config_id = manifest.get("id") if manifest else None
    return config_id if isinstance(config_id, str) and ADDON_ID.fullmatch(config_id) else None


def _data_folder(file: Path) -> Path | None:
    """The data folder of a QML file, relative to %LOCALAPPDATA%\\YASB\\data; None outside the config folder."""
    file = file.resolve()
    folder = next((real for folder in ADDON_FOLDERS if file.is_relative_to(real := folder.resolve())), None)
    if folder is None:
        return None
    parts = file.relative_to(folder).parts
    # The widget's folder; None for a loose file
    name = parts[0] if len(parts) > 1 else None
    # An addon: its own folder, in a config or not
    if name and "." in name:
        return Path(name)
    # An installed config: under its id
    if config_id := _config_id():
        return Path(config_id, name) if name else Path(config_id)
    # Your own config
    return Path(name) if name else None


class FileStore(QObject):
    """Reads and writes text files for QML."""

    @staticmethod
    def _path(path: str) -> Path | None:
        url = QUrl(path)
        if url.isLocalFile():
            path = url.toLocalFile()
        path = os.path.expanduser(os.path.expandvars(path.strip()))
        if not path:
            return None
        file = Path(path)
        return file if file.is_absolute() else Path(DEFAULT_CONFIG_DIRECTORY) / file

    @pyqtSlot(str, result="QString")
    def resolve(self, path: str) -> str:
        """Full path, or "" for an empty path."""
        file = self._path(path)
        return str(file) if file else ""

    @pyqtSlot(QObject, str, result="QString")
    def dataPath(self, folder: QObject, name: str) -> str:
        """Path of name in the data folder of the file that declared folder, a DataFolder. "" for a file with no data
        folder, or for a name that would leave the folder."""
        context = QQmlEngine.contextForObject(folder)
        url = context.baseUrl() if context else QUrl()
        data = _data_folder(Path(url.toLocalFile())) if url.isLocalFile() else None
        if data is None:
            logging.warning("A DataFolder works only in a widget, theme or layout folder, not in %s", url.toString())
            return ""
        file = PureWindowsPath(name)
        if not name.strip() or file.anchor or ".." in file.parts:
            logging.warning("%r is not a file name in the data folder %s", name, data)
            return ""
        return str(app_data_path() / "data" / data / file)

    @pyqtSlot(str, result="bool")
    def exists(self, path: str) -> bool:
        file = self._path(path)
        return file is not None and file.is_file()

    @pyqtSlot(str, result="QString")
    def read(self, path: str) -> str:
        """File text, or "" if missing or unreadable."""
        file = self._path(path)
        if file is None or not file.is_file():
            return ""
        try:
            return file.read_text(encoding="utf-8-sig", newline="")
        except (OSError, UnicodeDecodeError) as e:
            logging.warning("Could not read %s: %s", file, e)
            return ""

    @pyqtSlot(str, str, result="bool")
    def write(self, path: str, text: str) -> bool:
        """Writes text atomically, creating folders. False on failure."""
        file = self._path(path)
        if file is None:
            logging.warning("Could not write a file: no path given")
            return False
        temp = file.with_name(f"{file.name}.tmp")
        try:
            file.parent.mkdir(parents=True, exist_ok=True)
            temp.write_text(text, encoding="utf-8", newline="")
            temp.replace(file)
            return True
        except OSError as e:
            logging.warning("Could not write %s: %s", file, e)
            temp.unlink(missing_ok=True)
            return False
