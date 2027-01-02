import json
import logging
import os
import sqlite3
import subprocess
import urllib.parse
from pathlib import Path
from typing import Any

from PyQt6.QtCore import QObject, QTimer, pyqtProperty, pyqtSignal, pyqtSlot

from core.services.vscode.get_vscode_state_db_path import get_state_db_path
from core.utils.qml import qml_property
from core.utils.shell_utils import shell_open
from core.utils.win32.constants import SW_HIDE


def _uri_to_windows_path(uri: str) -> str:
    if uri.startswith("file:///") and "?" not in uri and "#" not in uri:
        path = uri[7:]
        if "%" in path:
            path = urllib.parse.unquote(path)
        if path.startswith("/"):
            path = path[1:]
        if len(path) >= 2 and path[1] == ":" and path[0].isalpha():
            path = f"{path[0].upper()}{path[1:]}"
        return path
    parsed = urllib.parse.urlparse(uri)
    path = urllib.parse.unquote(parsed.path) if "%" in parsed.path else parsed.path
    if parsed.netloc and parsed.netloc.lower() != "localhost":
        return f"//{parsed.netloc}{path}"
    if path.startswith("/"):
        path = path[1:]
    if len(path) >= 2 and path[1] == ":" and path[0].isalpha():
        path = f"{path[0].upper()}{path[1:]}"
    return path


def _remote_subtitle(netloc: str) -> str:
    lower = netloc.lower()
    if lower.startswith("wsl+"):
        distro = netloc[4:]
        return f"WSL ({distro})" if distro else "WSL"
    if lower.startswith("ssh-remote+"):
        host = netloc[11:]
        return f"SSH ({host})" if host else "SSH"
    if lower.startswith("dev-container+"):
        return "Dev Container"
    return f"Remote ({netloc})" if netloc else "Remote"


def _parse_entry(raw_entry: Any) -> dict[str, Any] | None:
    if not isinstance(raw_entry, dict):
        return None
    entry: dict[str, Any] = raw_entry
    workspace = entry.get("workspace")
    workspace_uri = workspace.get("configPath") if isinstance(workspace, dict) else None
    uri = entry.get("folderUri") or workspace_uri or entry.get("fileUri")
    if not isinstance(uri, str) or not uri:
        return None

    is_folder = bool(entry.get("folderUri") or workspace_uri)
    is_remote = uri.startswith("vscode-remote://")
    remote_authority = str(entry.get("remoteAuthority") or "")

    if is_remote:
        parsed = urllib.parse.urlparse(uri)
        display_path = urllib.parse.unquote(parsed.path) or uri
        basename = display_path.rstrip("/").rsplit("/", 1)[-1] or display_path
        netloc = remote_authority or urllib.parse.unquote(parsed.netloc)
        subtitle = _remote_subtitle(netloc)
    else:
        display_path = _uri_to_windows_path(uri)
        trimmed = display_path.replace("\\", "/").rstrip("/")
        basename = trimmed.rsplit("/", 1)[-1] if "/" in trimmed else trimmed
        subtitle = display_path

    label = entry.get("label")
    name = str(label) if isinstance(label, str) and label else (basename or display_path or uri)
    return {
        "uri": uri,
        "name": name,
        "path": display_path,
        "type": "folder" if is_folder else "file",
        "isRemote": is_remote,
        "remoteAuthority": remote_authority,
        "subtitle": subtitle,
    }


class VSCodeRecents(QObject):
    """Recent folders, workspaces, and files read from VS Code's state database."""

    settingsChanged = pyqtSignal()
    projectsChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._state_storage_path = ""
        self._cli_command = "code"
        self._default_db_path: str | None = None
        self._cached_stamp: tuple[tuple[int, int], tuple[int, int] | None] | None = None
        self._projects: list[dict[str, Any]] = []
        self._refresh_timer = QTimer(self)
        self._refresh_timer.setSingleShot(True)
        self._refresh_timer.setInterval(0)
        self._refresh_timer.timeout.connect(self.refresh)
        self._refresh_timer.start()

    @pyqtProperty(str, notify=settingsChanged)
    def stateStoragePath(self) -> str:
        return self._state_storage_path

    @stateStoragePath.setter
    def stateStoragePath(self, value: str) -> None:
        if value != self._state_storage_path:
            self._state_storage_path = value
            self._cached_stamp = None
            self.settingsChanged.emit()
            self._refresh_timer.start()

    @pyqtProperty(str, notify=settingsChanged)
    def cliCommand(self) -> str:
        return self._cli_command

    @cliCommand.setter
    def cliCommand(self, value: str) -> None:
        if value != self._cli_command:
            self._cli_command = value
            self.settingsChanged.emit()

    @qml_property("QVariantList", notify=projectsChanged)
    def projects(self) -> list[dict[str, Any]]:
        return self._projects

    def _resolved_db_path(self) -> str:
        if self._state_storage_path:
            return self._state_storage_path
        if self._default_db_path is None:
            self._default_db_path = get_state_db_path()
        return self._default_db_path

    @staticmethod
    def _state_stamp(db_path: str) -> tuple[tuple[int, int], tuple[int, int] | None] | None:
        try:
            db_stat = os.stat(db_path)
        except OSError:
            return None
        wal_stamp: tuple[int, int] | None = None
        try:
            wal_stat = os.stat(db_path + "-wal")
            wal_stamp = (wal_stat.st_mtime_ns, wal_stat.st_size)
        except OSError:
            pass
        return (db_stat.st_mtime_ns, db_stat.st_size), wal_stamp

    @pyqtSlot()
    def refresh(self) -> None:
        self._refresh_timer.stop()
        db_path = self._resolved_db_path()
        stamp = self._state_stamp(db_path)
        if stamp is None:
            if not self._state_storage_path:
                self._default_db_path = None
            self._cached_stamp = None
            if self._projects:
                self._projects = []
                self.projectsChanged.emit()
            return
        if stamp == self._cached_stamp:
            return

        entries: list[dict[str, Any]] = []
        try:
            db_uri = Path(os.path.abspath(db_path)).as_uri()
            conn = sqlite3.connect(f"{db_uri}?mode=ro", timeout=0.5, uri=True)
            try:
                row = conn.execute(
                    "SELECT value FROM ItemTable WHERE key = 'history.recentlyOpenedPathsList'"
                ).fetchone()
            finally:
                conn.close()
            if row and row[0]:
                data = json.loads(row[0])
                raw_entries = data.get("entries") if isinstance(data, dict) else None
                if isinstance(raw_entries, list):
                    for raw in raw_entries:
                        if (parsed := _parse_entry(raw)) is not None:
                            entries.append(parsed)
        except Exception as e:
            logging.error("Failed to read VS Code recents from %s: %s", db_path, e)
            return

        self._cached_stamp = stamp
        if entries != self._projects:
            self._projects = entries
            self.projectsChanged.emit()

    @pyqtSlot(str)
    def open(self, uri: str) -> None:
        if not uri or not uri.strip() or "\x00" in uri:
            return
        match = next((item for item in self._projects if item["uri"] == uri), None)
        is_folder = match["type"] != "file" if match is not None else True
        flag = "--folder-uri" if is_folder else "--file-uri"
        cli = self._cli_command.strip() or "code"
        shell_open(cli, parameters=subprocess.list2cmdline([flag, uri]), show_cmd=SW_HIDE)
