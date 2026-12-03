import logging
import os
from pathlib import Path

from PyQt6.QtCore import QObject, QUrl, pyqtSlot

from settings import DEFAULT_CONFIG_DIRECTORY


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
