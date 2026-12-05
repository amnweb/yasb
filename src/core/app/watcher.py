import hashlib
import logging
import os
import struct
from collections.abc import Callable
from contextlib import suppress
from ctypes import byref, string_at
from ctypes.wintypes import DWORD
from pathlib import Path

from PyQt6 import sip
from PyQt6.QtCore import QWinEventNotifier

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
        """A file or folder was written, created, deleted or renamed. A folder is looked through, as Windows names a
        folder moved in without the files in it."""
        if os.path.isdir(path):
            for file in Path(path).rglob("*"):
                if file.is_file():
                    self._changed(str(file))
        else:
            self._changed(path)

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
    """Watches the config tree and the folders of external layouts and themes in the current config."""

    def __init__(self, bar_manager: BarManager):
        self._bar_manager = bar_manager
        self._handler = FileModifiedEventHandler(bar_manager)
        self._config_dir = Path(get_config_dir())
        self._watches: dict[Path, FolderWatch] = {}
        self._sync_watches()
        bar_manager.config_reloaded.connect(self._sync_watches)

    def _sync_watches(self) -> None:
        desired = {self._config_dir} | {
            folder
            for folder in self._bar_manager.qml_folders()
            if folder.is_dir() and not folder.is_relative_to(self._config_dir)
        }
        for folder in self._watches.keys() - desired:
            self._watches.pop(folder).close()
        for folder in sorted(desired - self._watches.keys()):
            try:
                self._watches[folder] = FolderWatch(
                    folder, recursive=folder == self._config_dir, on_change=self._handler.file_changed
                )
            except OSError as e:
                logging.warning("Could not watch %s for changes: %s", folder, e)
        logging.info("Watching for changes: %s", ", ".join(str(folder) for folder in sorted(self._watches)))

    def stop(self) -> None:
        with suppress(TypeError):
            self._bar_manager.config_reloaded.disconnect(self._sync_watches)
        for watch in self._watches.values():
            watch.close()
        self._watches.clear()
