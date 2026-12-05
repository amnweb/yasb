import hashlib
import logging
import os
import struct
from collections.abc import Callable
from ctypes import byref, string_at
from ctypes.wintypes import DWORD
from pathlib import Path

from PyQt6 import sip
from PyQt6.QtCore import QWinEventNotifier

from core import widget_files
from core.bar.manager import BarManager
from core.bar.revisions import path_key
from core.config import get_config_dir, get_config_path
from core.utils.win32.bindings.kernel32 import (
    CancelIoEx,
    CloseHandle,
    CreateEvent,
    CreateFile,
    GetLastError,
    GetOverlappedResult,
    ReadDirectoryChangesOverlapped,
    ResetEvent,
)
from core.utils.win32.constants import (
    ERROR_NOTIFY_ENUM_DIR,
    FILE_ACTION_MODIFIED,
    FILE_FLAG_BACKUP_SEMANTICS,
    FILE_FLAG_OVERLAPPED,
    FILE_LIST_DIRECTORY,
    FILE_NOTIFY_CHANGE_DIR_NAME,
    FILE_NOTIFY_CHANGE_FILE_NAME,
    FILE_NOTIFY_CHANGE_LAST_WRITE,
    FILE_SHARE_DELETE,
    FILE_SHARE_READ,
    FILE_SHARE_WRITE,
    INVALID_HANDLE_VALUE,
    OPEN_EXISTING,
)
from core.utils.win32.structs import OVERLAPPED

# 64 KB is the most Windows allows when the config folder is on a network drive, so this keeps that case working.
_BUFFER_SIZE = 64 * 1024
_NOTIFY_FILTER = FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE


class FileModifiedEventHandler:
    """Passes changes of config.yaml and of QML files on to the bar manager, once per new content."""

    def __init__(self, bar_manager: BarManager):
        self.bar_manager = bar_manager
        self._config_key = path_key(get_config_path())
        self._last_config_hash = self._file_hash(get_config_path())
        self._qml_hashes: dict[str, str | None] = {}

    def _file_hash(self, path: str) -> str | None:
        try:
            with open(path, "rb") as f:
                return hashlib.md5(f.read()).hexdigest()
        except Exception:
            return None

    def file_changed(self, path: str) -> None:
        """A file or folder changed."""
        if os.path.isdir(path):
            self._look_through(Path(path))
        else:
            self._changed(path)

    def _look_through(self, folder: Path) -> None:
        """Windows gives just the folder when one is moved in or too much changed at once. Only YASB's own files in it
        are checked."""
        widgets = widget_files.USER_WIDGETS_DIR
        files = [Path(get_config_path()), *self.bar_manager.named_files()]
        if widgets.is_relative_to(folder):
            files += widgets.rglob("*.qml")
        elif folder.is_relative_to(widgets):
            files += folder.rglob("*.qml")
        for file in files:
            if file.is_relative_to(folder) and file.is_file():
                self._changed(str(file))

    def _changed(self, path: str) -> None:
        key = path_key(path)
        if key == self._config_key:
            new_hash = self._file_hash(path)
            if new_hash and new_hash != self._last_config_hash:
                self._last_config_hash = new_hash
                self.bar_manager.config_modified.emit()
        # A QML file no bar loads, such as a backup, isn't even read
        elif path.lower().endswith(".qml") and self.bar_manager.uses_file(path):
            new_hash = self._file_hash(path)
            if key in self._qml_hashes and self._qml_hashes[key] == new_hash:
                return
            self._qml_hashes[key] = new_hash
            self.bar_manager.qml_changed.emit(path)


class FolderWatch:
    """A folder Windows reports changes in. Nothing runs until a change comes: Windows then sets an event, and Qt calls
    on_change on the main thread with the full path of each file or folder it names."""

    def __init__(self, folder: Path, *, recursive: bool, on_change: Callable[[str], None]):
        self.folder = folder
        self._recursive = recursive
        self._on_change = on_change
        self._pending = False
        self._closed = False
        self._handle = CreateFile(
            str(folder),
            FILE_LIST_DIRECTORY,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            None,
            OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED,
        )
        if self._handle in (None, INVALID_HANDLE_VALUE):
            raise OSError(GetLastError(), f"Could not open {folder}")
        self._event = CreateEvent(None, True, False, None)
        # Windows writes into these while a read is pending. DWORDs, as it needs the buffer DWORD-aligned.
        self._buffer = (DWORD * (_BUFFER_SIZE // 4))()
        self._overlapped = OVERLAPPED(hEvent=self._event)
        self._notifier = QWinEventNotifier(sip.voidptr(self._event))
        self._notifier.activated.connect(self._read)
        if not self._listen():
            error = GetLastError()
            self.close()
            raise OSError(error, f"Could not watch {folder}")

    def _listen(self) -> bool:
        ResetEvent(self._event)
        self._pending = ReadDirectoryChangesOverlapped(
            self._handle, self._buffer, self._recursive, _NOTIFY_FILTER, byref(self._overlapped)
        )
        return self._pending

    def _read(self) -> None:
        if self._closed:
            return
        ok, size = GetOverlappedResult(self._handle, byref(self._overlapped), False)
        self._pending = False
        error = 0 if ok else GetLastError()
        if error not in (0, ERROR_NOTIFY_ENUM_DIR):
            logging.warning("Stopped watching %s for changes. Err: %s", self.folder, error)
            self.close()
            return
        # Copied before the next read, which Windows writes into the same buffer
        data = string_at(self._buffer, size)
        if not self._listen():
            logging.warning("Stopped watching %s for changes. Err: %s", self.folder, GetLastError())
            self.close()
        if not data:
            # More changes came at once than Windows could list, so the whole folder is looked through
            self._on_change(str(self.folder))
            return
        offset = 0
        while True:
            next_entry, action, name_length = struct.unpack_from("<III", data, offset)
            path = os.path.join(self.folder, data[offset + 12 : offset + 12 + name_length].decode("utf-16-le"))
            # A folder is written to whenever a file in it changes, and that file comes on its own
            if action != FILE_ACTION_MODIFIED or not os.path.isdir(path):
                self._on_change(path)
            if not next_entry:
                break
            offset += next_entry

    def close(self) -> None:
        if self._closed:
            return
        self._closed = True
        self._notifier.setEnabled(False)
        if self._pending:
            CancelIoEx(self._handle, byref(self._overlapped))
            # Windows may write into the buffer until the cancel is done
            GetOverlappedResult(self._handle, byref(self._overlapped), True)
            self._pending = False
        CloseHandle(self._handle)
        CloseHandle(self._event)


class ConfigWatcher:
    """Watches the config folder with its subfolders, and the folder of each layout and theme config.yaml names
    outside it."""

    def __init__(self, bar_manager: BarManager):
        self._bar_manager = bar_manager
        self._handler = FileModifiedEventHandler(bar_manager)
        self._watches: list[FolderWatch] = []
        self._config_dir = Path(get_config_dir())
        self._watch(self._config_dir, recursive=True)
        self._outside_folders: list[Path] | None = None
        self._watch_outside()
        # Runs after the bar manager's slot, so the bars already have the new config
        bar_manager.config_modified.connect(self._watch_outside)

    def _watch_outside(self) -> None:
        """Watches the folders of layouts and themes outside the config folder. Checked again on every config change."""
        folders = sorted(
            folder
            for folder in self._bar_manager.qml_folders()
            if folder.is_dir() and not folder.is_relative_to(self._config_dir)
        )
        if folders == self._outside_folders:
            return
        self._outside_folders = folders
        for watch in [watch for watch in self._watches if watch.folder != self._config_dir]:
            watch.close()
            self._watches.remove(watch)
        for folder in folders:
            self._watch(folder, recursive=False)
        logging.info("Watching for changes: %s", ", ".join(str(watch.folder) for watch in self._watches))

    def _watch(self, folder: Path, *, recursive: bool) -> None:
        try:
            self._watches.append(FolderWatch(folder, recursive=recursive, on_change=self._handler.file_changed))
        except OSError as e:
            logging.warning("Could not watch %s for changes: %s", folder, e)

    def stop(self) -> None:
        for watch in self._watches:
            watch.close()
        self._watches.clear()
