"""Foreground window AppMenu (#1052) and LeopardWM (#1050) helpers."""

from __future__ import annotations

import ctypes
import json
import subprocess
from ctypes.wintypes import DWORD
from typing import Any

from PyQt6 import sip
from PyQt6.QtCore import QObject, QTimer, pyqtProperty, pyqtSignal, pyqtSlot

from core.utils.qml import qml_property
from core.utils.win32.bindings.user32 import (
    GetForegroundWindow,
    GetMenu,
    GetMenuItemCount,
    GetMenuItemID,
    GetMenuString,
    GetSubMenu,
    GetWindowText,
    GetWindowThreadProcessId,
    PostMessage,
)
from core.utils.worker import run_in_worker

_MF_BYPOSITION = 0x00000400
_WM_COMMAND = 0x0111


def _window_process_name(hwnd: int) -> str:
    pid = DWORD(0)
    GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
    if not pid.value:
        return ""
    from core.utils.win32.system_functions import get_process_info

    try:
        info = get_process_info(pid.value)
        return str((info or {}).get("name") or "")
    except Exception:
        return ""


def _read_win32_menubar(hwnd: int, max_items: int) -> list[dict[str, Any]]:
    hmenu = GetMenu(hwnd)
    if not hmenu:
        return []
    count = min(max_items, max(0, GetMenuItemCount(hmenu)))
    items: list[dict[str, Any]] = []
    for pos in range(count):
        title = GetMenuString(hmenu, pos, _MF_BYPOSITION).replace("&", "").strip()
        if not title:
            continue
        sub = GetSubMenu(hmenu, pos)
        sub_items: list[dict[str, Any]] = []
        if sub:
            sub_count = min(20, max(0, GetMenuItemCount(sub)))
            for s_pos in range(sub_count):
                s_title = GetMenuString(sub, s_pos, _MF_BYPOSITION).replace("&", "").strip()
                cmd_id = GetMenuItemID(sub, s_pos)
                if s_title and cmd_id != 0xFFFFFFFF:
                    sub_items.append({"title": s_title, "commandId": int(cmd_id)})
        items.append({"title": title, "children": sub_items})
    return items


class AppMenuService(QObject):
    """Reads classic Win32 menu bar items for the active foreground window (#1052)."""

    menuChanged = pyqtSignal()
    settingsChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._active = True
        self._max_items = 6
        self._excluded: set[str] = set()
        self._hwnd = 0
        self._app_name = ""
        self._items: list[dict[str, Any]] = []
        self._timer = QTimer(self)
        self._timer.setInterval(400)
        self._timer.timeout.connect(self.refresh)
        QTimer.singleShot(0, self._start)

    def _start(self) -> None:
        if not sip.isdeleted(self) and self._active:
            self.refresh()
            self._timer.start()

    @qml_property(str, notify=menuChanged)
    def appName(self) -> str:
        return self._app_name

    @qml_property("QVariantList", notify=menuChanged)
    def items(self) -> list[dict[str, Any]]:
        return self._items

    @pyqtProperty(bool, notify=settingsChanged)
    def active(self) -> bool:
        return self._active

    @active.setter
    def active(self, value: bool) -> None:
        val = bool(value)
        if val != self._active:
            self._active = val
            self.settingsChanged.emit()
            if val:
                self.refresh()
                self._timer.start()
            else:
                self._timer.stop()

    @pyqtProperty(int, notify=settingsChanged)
    def maxTopLevelItems(self) -> int:
        return self._max_items

    @maxTopLevelItems.setter
    def maxTopLevelItems(self, value: int) -> None:
        clamped = max(1, min(16, int(value)))
        if clamped != self._max_items:
            self._max_items = clamped
            self.settingsChanged.emit()

    @pyqtProperty("QVariantList", notify=settingsChanged)
    def excludedProcesses(self) -> list[str]:
        return sorted(self._excluded)

    @excludedProcesses.setter
    def excludedProcesses(self, value: list[Any]) -> None:
        next_set = {str(v).strip().lower() for v in (value or []) if str(v).strip()}
        if next_set != self._excluded:
            self._excluded = next_set
            self.settingsChanged.emit()

    @pyqtSlot()
    def refresh(self) -> None:
        hwnd = int(GetForegroundWindow())
        if not hwnd or hwnd == self._hwnd:
            return
        self._hwnd = hwnd
        proc = _window_process_name(hwnd)
        if proc.lower() in self._excluded:
            self._app_name = ""
            self._items = []
            self.menuChanged.emit()
            return
        self._app_name = proc.removesuffix(".exe") or GetWindowText(hwnd).strip()
        self._items = _read_win32_menubar(hwnd, self._max_items)
        self.menuChanged.emit()

    @pyqtSlot(int)
    def invokeCommand(self, command_id: int) -> None:
        if self._hwnd and command_id > 0:
            PostMessage(self._hwnd, _WM_COMMAND, command_id, 0)


def parse_leopard_state(raw_json: str) -> dict[str, Any]:
    """Parse LeopardWM JSON query output into normalized workspace state."""
    data = json.loads(raw_json)
    if not isinstance(data, dict):
        return {"connected": False, "workspaces": [], "activeLayout": "", "focusedIndex": 0}
    raw_ws = data.get("workspaces") or []
    workspaces: list[dict[str, Any]] = []
    focused_idx = 0
    for idx, entry in enumerate(raw_ws):
        if not isinstance(entry, dict):
            continue
        focused = bool(entry.get("focused", False))
        if focused:
            focused_idx = idx
        workspaces.append(
            {
                "index": int(entry.get("index", idx + 1)),
                "name": str(entry.get("name") or idx + 1),
                "focused": focused,
                "occupied": bool(entry.get("windows", 0) or entry.get("occupied", False)),
            }
        )
    return {
        "connected": True,
        "workspaces": workspaces,
        "activeLayout": str(data.get("layout") or data.get("activeLayout") or ""),
        "focusedIndex": focused_idx,
    }


class LeopardWmService(QObject):
    """Lightweight CLI/IPC bridge for LeopardWM workspaces and layout control (#1050)."""

    stateChanged = pyqtSignal()
    settingsChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._cli_path = "leopardwm-cli"
        self._active = True
        self._interval_ms = 2000
        self._connected = False
        self._workspaces: list[dict[str, Any]] = []
        self._active_layout = ""
        self._in_flight = False
        self._timer = QTimer(self)
        self._timer.timeout.connect(self.refresh)
        QTimer.singleShot(0, self.refresh)

    @qml_property(bool, notify=stateChanged)
    def connected(self) -> bool:
        return self._connected

    @qml_property("QVariantList", notify=stateChanged)
    def workspaces(self) -> list[dict[str, Any]]:
        return self._workspaces

    @qml_property(str, notify=stateChanged)
    def activeLayout(self) -> str:
        return self._active_layout

    @pyqtProperty(str, notify=settingsChanged)
    def cliPath(self) -> str:
        return self._cli_path

    @cliPath.setter
    def cliPath(self, value: str) -> None:
        cleaned = (value or "leopardwm-cli").strip()
        if cleaned != self._cli_path:
            self._cli_path = cleaned
            self.settingsChanged.emit()

    @pyqtProperty(bool, notify=settingsChanged)
    def active(self) -> bool:
        return self._active

    @active.setter
    def active(self, value: bool) -> None:
        val = bool(value)
        if val != self._active:
            self._active = val
            self.settingsChanged.emit()
            if val:
                self.refresh()
                if self._connected:
                    self._timer.start(self._interval_ms)
            else:
                self._timer.stop()

    @pyqtSlot()
    def refresh(self) -> None:
        if self._in_flight:
            return
        cli = self._cli_path
        self._in_flight = True

        def _query() -> dict[str, Any]:
            try:
                proc = subprocess.run(
                    [cli, "state", "--json"],
                    capture_output=True,
                    text=True,
                    timeout=2,
                    creationflags=subprocess.CREATE_NO_WINDOW,
                )
                if proc.returncode != 0 or not proc.stdout.strip():
                    return {"connected": False, "workspaces": [], "activeLayout": ""}
                return parse_leopard_state(proc.stdout)
            except OSError, subprocess.SubprocessError, ValueError:
                return {"connected": False, "workspaces": [], "activeLayout": ""}

        run_in_worker(_query, self._on_done, "Failed to query LeopardWM state")

    def _on_done(self, result: object, error: str) -> None:
        if sip.isdeleted(self):
            return
        self._in_flight = False
        if not error and isinstance(result, dict):
            self._connected = bool(result.get("connected", False))
            self._workspaces = list(result.get("workspaces") or [])
            self._active_layout = str(result.get("activeLayout") or "")
            self.stateChanged.emit()
            if self._connected and self._active:
                self._timer.start(self._interval_ms)
            else:
                self._timer.stop()

    def _send_action(self, *args: str) -> None:
        cli = self._cli_path
        run_in_worker(
            lambda: subprocess.run(
                [cli, *args],
                capture_output=True,
                timeout=2,
                creationflags=subprocess.CREATE_NO_WINDOW,
            ),
            lambda _res, _err: self.refresh() if not sip.isdeleted(self) else None,
            "LeopardWM command failed",
        )

    @pyqtSlot(int)
    def focusWorkspace(self, index: int) -> None:
        self._send_action("focus-workspace", str(int(index)))

    @pyqtSlot()
    def cycleLayout(self) -> None:
        self._send_action("cycle-layout")
