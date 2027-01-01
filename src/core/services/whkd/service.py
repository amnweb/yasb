import json
import logging
import os
import threading
from ctypes import WinError, byref, create_string_buffer, string_at
from ctypes.wintypes import HANDLE
from pathlib import Path
from typing import Any

from PyQt6.QtCore import QFileSystemWatcher, QObject, QTimer, pyqtProperty, pyqtSignal, pyqtSlot

from core.utils.qml import qml_property
from core.utils.win32.bindings.kernel32 import (
    CancelIoEx,
    CloseHandle,
    CreateEvent,
    CreateFile,
    GetLastError,
    GetOverlappedResult,
    ReadFileOverlapped,
    SetEvent,
    WaitForMultipleObjects,
)
from core.utils.win32.constants import (
    ERROR_BROKEN_PIPE,
    ERROR_IO_PENDING,
    ERROR_MORE_DATA,
    ERROR_OPERATION_ABORTED,
    FILE_FLAG_OVERLAPPED,
    GENERIC_READ,
    INFINITE,
    INVALID_HANDLE_VALUE,
    OPEN_EXISTING,
    WAIT_FAILED,
    WAIT_OBJECT_0,
)
from core.utils.win32.structs import OVERLAPPED

logger = logging.getLogger("whkd")

DEFAULT_PIPE_NAME = r"\\.\pipe\whkd"
PIPE_BUFFER_SIZE = 4096
MAX_PIPE_MESSAGE_BYTES = 64 * 1024
MAX_CONFIG_BYTES = 2 * 1024 * 1024
RECONNECT_DELAY_SECS = 1.0
MAX_RECONNECT_DELAY_SECS = 5.0
_BLOCKED_OPEN_SUFFIXES = frozenset(
    {".exe", ".bat", ".cmd", ".com", ".ps1", ".vbs", ".vbe", ".js", ".jse", ".wsf", ".msi", ".scr"}
)


def resolve_whkdrc_path(config_path: str = "") -> Path:
    """Resolve the whkdrc path from explicit setting, WHKD_CONFIG_HOME, or ~/.config/whkdrc."""
    if config_path.strip():
        return Path(config_path.strip()).expanduser()
    if env_home := os.environ.get("WHKD_CONFIG_HOME", "").strip():
        return Path(env_home).expanduser() / "whkdrc"
    return Path.home() / ".config" / "whkdrc"


def parse_whkdrc(text: str) -> list[dict[str, Any]]:
    """Parse whkdrc contents into section headers and keybinding dictionaries."""
    entries: list[dict[str, Any]] = []
    current_section = ""
    for raw_line in text.splitlines():
        stripped = raw_line.strip()
        if not stripped:
            continue
        if stripped.startswith("##"):
            header = stripped.lstrip("#").strip()
            current_section = header
            entries.append(
                {
                    "isHeader": True,
                    "header": header,
                    "keys": "",
                    "command": "",
                    "section": current_section,
                }
            )
            continue
        if stripped.startswith("#") or stripped.startswith(".shell"):
            continue
        line_no_comment = raw_line.split("#", 1)[0].strip()
        if not line_no_comment or ":" not in line_no_comment:
            continue
        keys, command = line_no_comment.split(":", 1)
        keys_clean = keys.strip()
        command_clean = command.strip()
        if keys_clean and command_clean:
            entries.append(
                {
                    "isHeader": False,
                    "header": "",
                    "keys": keys_clean,
                    "command": command_clean,
                    "section": current_section,
                }
            )
    return entries


def _parse_pipe_mode(message: str) -> str:
    text = message.strip()
    if not text:
        return ""
    if text.startswith("{"):
        try:
            payload = json.loads(text)
            if isinstance(payload, dict):
                for key in ("mode", "active_mode", "name", "event"):
                    value = payload.get(key)
                    if isinstance(value, str) and value.strip():
                        return value.strip()
        except json.JSONDecodeError:
            pass
    if text.lower().startswith("mode:"):
        return text.split(":", 1)[1].strip()
    return text


class _PipeControl:
    """Thread-safe stop/wake state outliving QObject destruction."""

    def __init__(self) -> None:
        self.stop_event = threading.Event()
        self.lock = threading.Lock()
        self.wake_event = 0

    def signal_stop(self) -> None:
        self.stop_event.set()
        with self.lock:
            if self.wake_event:
                SetEvent(self.wake_event)


class WhkdService(QObject):
    """Watches whkdrc keybindings and listens to the WHKD named pipe in a background thread."""

    configChanged = pyqtSignal()
    stateChanged = pyqtSignal()
    settingsChanged = pyqtSignal()
    _pipe_mode_received = pyqtSignal(str)
    _pipe_connected_changed = pyqtSignal(bool)

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._config_path = ""
        self._pipe_name = DEFAULT_PIPE_NAME
        self._active_mode = ""
        self._connected = False
        self._config_exists = False
        self._resolved_config_path = ""
        self._keybindings: list[dict[str, Any]] = []
        self._error = ""

        self._watcher = QFileSystemWatcher(self)
        self._watcher.fileChanged.connect(self._on_file_changed)
        self._config_stat: tuple[str, int, int] | None = None
        self._reload_timer = QTimer(self)
        self._reload_timer.setSingleShot(True)
        self._reload_timer.setInterval(50)
        self._reload_timer.timeout.connect(self.reload)

        self._pipe_ctrl = _PipeControl()
        self._thread: threading.Thread | None = None

        self._pipe_mode_received.connect(self._on_pipe_mode)
        self._pipe_connected_changed.connect(self._on_pipe_connected)

        self._start_timer = QTimer(self)
        self._start_timer.setSingleShot(True)
        self._start_timer.setInterval(0)
        self._start_timer.timeout.connect(self._initialize)
        self._start_timer.start()

        ctrl = self._pipe_ctrl
        self.destroyed.connect(lambda *_: ctrl.signal_stop())

    def _get_config_path(self) -> str:
        return self._config_path

    def _set_config_path(self, value: str) -> None:
        if value == self._config_path:
            return
        self._config_path = value
        self._config_stat = None
        self.settingsChanged.emit()
        self.reload()

    configPath = pyqtProperty(str, _get_config_path, _set_config_path, notify=settingsChanged)

    def _get_pipe_name(self) -> str:
        return self._pipe_name

    def _set_pipe_name(self, value: str) -> None:
        target = value.strip() or DEFAULT_PIPE_NAME
        if target == self._pipe_name:
            return
        self._pipe_name = target
        self.settingsChanged.emit()
        if self._thread is not None:
            self.stop()
            self.start()

    pipeName = pyqtProperty(str, _get_pipe_name, _set_pipe_name, notify=settingsChanged)

    @qml_property(str, notify=stateChanged)
    def activeMode(self) -> str:
        return self._active_mode

    @qml_property(bool, notify=stateChanged)
    def connected(self) -> bool:
        return self._connected

    @qml_property(str, notify=stateChanged)
    def error(self) -> str:
        return self._error

    @qml_property(bool, notify=configChanged)
    def configExists(self) -> bool:
        return self._config_exists

    @qml_property(str, notify=configChanged)
    def resolvedConfigPath(self) -> str:
        return self._resolved_config_path

    @qml_property("QVariantList", notify=configChanged)
    def keybindings(self) -> list[dict[str, Any]]:
        return self._keybindings

    @pyqtSlot()
    def _initialize(self) -> None:
        self.reload()
        self.start()

    def _clear_watcher(self) -> None:
        watched = self._watcher.files()
        if watched:
            self._watcher.removePaths(watched)

    def _sync_watcher(self, resolved: str) -> None:
        watched = self._watcher.files()
        if watched == [resolved]:
            return
        self._clear_watcher()
        self._watcher.addPath(resolved)

    @pyqtSlot()
    def reload(self) -> None:
        """Reload and watch the whkdrc configuration file when it changes."""
        path = resolve_whkdrc_path(self._config_path)
        resolved = str(path)
        try:
            is_file = path.is_file()
            stat = path.stat() if is_file else None
        except OSError as exc:
            self._clear_watcher()
            self._resolved_config_path = resolved
            self._config_stat = None
            self._keybindings = []
            self._config_exists = False
            self._error = str(exc)
            self.configChanged.emit()
            return

        if stat is None:
            self._clear_watcher()
            if (
                self._resolved_config_path == resolved
                and not self._config_exists
                and not self._keybindings
                and self._error == ""
            ):
                return
            self._resolved_config_path = resolved
            self._config_stat = None
            self._keybindings = []
            self._config_exists = False
            self._error = ""
            self.configChanged.emit()
            return

        stat_key = (resolved, stat.st_mtime_ns, stat.st_size)
        self._sync_watcher(resolved)
        if self._config_exists and self._error == "" and self._config_stat == stat_key:
            return

        if stat.st_size > MAX_CONFIG_BYTES:
            self._resolved_config_path = resolved
            self._config_stat = None
            self._keybindings = []
            self._config_exists = False
            self._error = "whkdrc exceeds maximum size"
            self.configChanged.emit()
            return

        try:
            content = path.read_text(encoding="utf-8", errors="replace")
        except OSError as exc:
            self._clear_watcher()
            self._resolved_config_path = resolved
            self._config_stat = None
            self._keybindings = []
            self._config_exists = False
            self._error = str(exc)
            self.configChanged.emit()
            return

        new_bindings = parse_whkdrc(content)
        self._config_stat = stat_key
        if (
            self._resolved_config_path == resolved
            and self._config_exists
            and self._error == ""
            and new_bindings == self._keybindings
        ):
            return

        self._resolved_config_path = resolved
        self._keybindings = new_bindings
        self._config_exists = True
        self._error = ""
        self.configChanged.emit()

    @pyqtSlot(str)
    def _on_file_changed(self, _path: str) -> None:
        self._reload_timer.start()

    @pyqtSlot()
    def openConfig(self) -> None:
        path = resolve_whkdrc_path(self._config_path)
        if path.is_file() and path.suffix.lower() not in _BLOCKED_OPEN_SUFFIXES:
            os.startfile(str(path))

    @pyqtSlot()
    def start(self) -> None:
        """Start listening to the WHKD named pipe on a background thread."""
        ctrl = self._pipe_ctrl
        with ctrl.lock:
            if self._thread is not None and self._thread.is_alive():
                return
            ctrl.stop_event.clear()
            wake_event = CreateEvent(None, True, False, None)
            if not wake_event:
                logger.warning("Failed to create WHKD wake event")
                return
            ctrl.wake_event = wake_event
            pipe_name = self._pipe_name
            thread = threading.Thread(
                target=self._pipe_loop,
                args=(pipe_name, wake_event, ctrl),
                name="WhkdPipeListener",
                daemon=True,
            )
            self._thread = thread
            thread.start()

    @pyqtSlot()
    def stop(self) -> None:
        """Signal the background pipe listener to exit and wait cleanly."""
        ctrl = self._pipe_ctrl
        ctrl.signal_stop()
        with ctrl.lock:
            thread = self._thread
        if thread is not None and thread.is_alive() and threading.current_thread() is not thread:
            thread.join(timeout=2.0)
        with ctrl.lock:
            if self._thread is thread and (thread is None or not thread.is_alive()):
                self._thread = None

    @pyqtSlot(str)
    def _on_pipe_mode(self, mode: str) -> None:
        if mode != self._active_mode:
            self._active_mode = mode
            self.stateChanged.emit()

    @pyqtSlot(bool)
    def _on_pipe_connected(self, connected: bool) -> None:
        if connected != self._connected:
            self._connected = connected
            self.stateChanged.emit()

    def _pipe_loop(self, pipe_name: str, wake_event: int, ctrl: _PipeControl) -> None:
        io_event = CreateEvent(None, True, False, None)
        if not io_event:
            with ctrl.lock:
                if ctrl.wake_event == wake_event:
                    ctrl.wake_event = 0
            CloseHandle(wake_event)
            return
        buffer = create_string_buffer(PIPE_BUFFER_SIZE)
        reconnect_delay = RECONNECT_DELAY_SECS
        try:
            while not ctrl.stop_event.is_set():
                pipe = CreateFile(
                    pipe_name,
                    GENERIC_READ,
                    0,
                    None,
                    OPEN_EXISTING,
                    FILE_FLAG_OVERLAPPED,
                    None,
                )
                if pipe == INVALID_HANDLE_VALUE:
                    self._emit_connected(False)
                    if ctrl.stop_event.wait(reconnect_delay):
                        break
                    reconnect_delay = min(reconnect_delay * 2.0, MAX_RECONNECT_DELAY_SECS)
                    continue

                reconnect_delay = RECONNECT_DELAY_SECS
                self._emit_connected(True)
                try:
                    self._read_pipe_stream(pipe, io_event, buffer, ctrl)
                except OSError as exc:
                    logger.debug("WHKD pipe stream error: %s", exc)
                finally:
                    CloseHandle(pipe)
                    self._emit_connected(False)

                if not ctrl.stop_event.is_set():
                    ctrl.stop_event.wait(RECONNECT_DELAY_SECS)
        finally:
            CloseHandle(io_event)
            with ctrl.lock:
                if ctrl.wake_event == wake_event:
                    ctrl.wake_event = 0
            CloseHandle(wake_event)

    def _emit_connected(self, connected: bool) -> None:
        if not self._pipe_ctrl.stop_event.is_set():
            try:
                self._pipe_connected_changed.emit(connected)
            except RuntimeError:
                pass

    def _emit_mode(self, mode: str) -> None:
        if not self._pipe_ctrl.stop_event.is_set() and mode:
            try:
                self._pipe_mode_received.emit(mode)
            except RuntimeError:
                pass

    def _wait_overlapped(self, pipe: int, io_event: int, overlapped: OVERLAPPED, ctrl: _PipeControl) -> bool:
        with ctrl.lock:
            wake = ctrl.wake_event
        if not wake or ctrl.stop_event.is_set():
            CancelIoEx(pipe, byref(overlapped))
            GetOverlappedResult(pipe, byref(overlapped), True)
            return False
        handles = (HANDLE * 2)(io_event, wake)
        result = WaitForMultipleObjects(2, handles, False, INFINITE)
        if result == WAIT_OBJECT_0:
            return True
        error = GetLastError() if result == WAIT_FAILED else 0
        CancelIoEx(pipe, byref(overlapped))
        GetOverlappedResult(pipe, byref(overlapped), True)
        if error:
            raise WinError(error)
        return False

    def _read_pipe_stream(self, pipe: int, io_event: int, buffer: Any, ctrl: _PipeControl) -> None:
        pending_bytes = b""
        while not ctrl.stop_event.is_set():
            chunks: list[bytes] = []
            total_bytes = 0
            while True:
                overlapped = OVERLAPPED(hEvent=io_event)
                if not ReadFileOverlapped(pipe, buffer, byref(overlapped)):
                    error = GetLastError()
                    if error == ERROR_IO_PENDING:
                        if not self._wait_overlapped(pipe, io_event, overlapped, ctrl):
                            return
                    elif error in (ERROR_BROKEN_PIPE, ERROR_OPERATION_ABORTED):
                        return
                    elif error != ERROR_MORE_DATA:
                        logger.debug("WHKD pipe read error: %s", error)
                        return
                ok, size = GetOverlappedResult(pipe, byref(overlapped), False)
                if not ok:
                    error = GetLastError()
                    if error == ERROR_MORE_DATA:
                        total_bytes += size
                        if total_bytes > MAX_PIPE_MESSAGE_BYTES:
                            logger.warning("WHKD pipe message exceeded %d bytes; resetting", MAX_PIPE_MESSAGE_BYTES)
                            return
                        chunks.append(string_at(buffer, size))
                        continue
                    if error not in (ERROR_BROKEN_PIPE, ERROR_OPERATION_ABORTED):
                        logger.debug("WHKD pipe overlapped result error: %s", error)
                    return
                if size == 0:
                    return
                total_bytes += size
                if total_bytes > MAX_PIPE_MESSAGE_BYTES:
                    logger.warning("WHKD pipe message exceeded %d bytes; resetting", MAX_PIPE_MESSAGE_BYTES)
                    return
                chunks.append(string_at(buffer, size))
                break

            raw = pending_bytes + b"".join(chunks)
            if len(raw) > MAX_PIPE_MESSAGE_BYTES:
                logger.warning("WHKD pipe buffer exceeded %d bytes; resetting", MAX_PIPE_MESSAGE_BYTES)
                return
            if b"\n" in raw:
                lines = raw.split(b"\n")
                pending_bytes = lines.pop()
                for line in lines:
                    if mode := _parse_pipe_mode(line.decode("utf-8", errors="replace")):
                        self._emit_mode(mode)
            elif b"\x00" in raw:
                parts = raw.split(b"\x00")
                pending_bytes = parts.pop()
                for part in parts:
                    if mode := _parse_pipe_mode(part.decode("utf-8", errors="replace")):
                        self._emit_mode(mode)
            else:
                if mode := _parse_pipe_mode(raw.decode("utf-8", errors="replace")):
                    self._emit_mode(mode)
                pending_bytes = b""
