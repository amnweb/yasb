"""Lightweight Win32, Qt clipboard, registry, and drive helpers for community widgets."""

from __future__ import annotations

import colorsys
import re
import subprocess
import winreg
from typing import Any, cast

from PyQt6 import sip
from PyQt6.QtCore import QObject, QTimer, pyqtProperty, pyqtSignal, pyqtSlot
from PyQt6.QtGui import QGuiApplication

from core.utils.qml import qml_property
from core.utils.win32.bindings.gdi32 import CreateDisplayDC, DeleteDC, GetPixel
from core.utils.win32.bindings.kernel32 import (
    GetDiskFreeSpaceEx,
    GetDriveType,
    GetLogicalDrives,
    SetThreadExecutionState,
    get_volume_label,
)
from core.utils.win32.bindings.user32 import GetCursorPos, GetDC, GetKeyState, ReleaseDC, keybd_event
from core.utils.worker import run_in_worker

_VK_MAP = {"caps": 0x14, "num": 0x90, "scroll": 0x91}
_KEYEVENTF_KEYUP = 0x0002

_ES_CONTINUOUS = 0x80000000
_ES_SYSTEM_REQUIRED = 0x00000001
_ES_DISPLAY_REQUIRED = 0x00000002

_DRIVE_REMOVABLE = 2
_CONSENT_BASE = r"SOFTWARE\Microsoft\Windows\CurrentVersion\CapabilityAccessManager\ConsentStore"
_SECRET_RE = re.compile(
    r"(?:ghp_[A-Za-z0-9]{20,}|sk-[A-Za-z0-9\-_]{20,}|AIza[0-9A-Za-z\-_]{25,}|Bearer\s+[A-Za-z0-9\-._~+/]+=*)"
)
_NON_DIGITS_RE = re.compile(r"\D+")


def _key_toggled(vk: int) -> bool:
    return bool(GetKeyState(vk) & 1)


def read_lock_states() -> tuple[bool, bool, bool]:
    """Return (caps_lock, num_lock, scroll_lock) toggle states."""
    return _key_toggled(0x14), _key_toggled(0x90), _key_toggled(0x91)


def _scan_consent_apps(capability: str) -> list[str]:
    """Return app names currently using `webcam` or `microphone` (LastUsedTimeStop == 0)."""
    active_apps: list[str] = []
    sub_paths = (rf"{_CONSENT_BASE}\{capability}", rf"{_CONSENT_BASE}\{capability}\NonPackaged")
    for sub_path in sub_paths:
        try:
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, sub_path) as root_key:
                idx = 0
                while True:
                    try:
                        name = winreg.EnumKey(root_key, idx)
                    except OSError:
                        break
                    idx += 1
                    if name == "NonPackaged":
                        continue
                    try:
                        with winreg.OpenKey(root_key, name) as app_key:
                            stop_val, _ = winreg.QueryValueEx(app_key, "LastUsedTimeStop")
                    except OSError:
                        continue
                    if stop_val == 0:
                        label = name.replace("#", "\\").rsplit("\\", 1)[-1].split("_", 1)[0]
                        if label and label not in active_apps:
                            active_apps.append(label)
        except OSError:
            continue
    return active_apps


def format_color_values(r: int, g: int, b: int, uppercase_hex: bool = True) -> dict[str, str]:
    """Format 8-bit RGB channels into hex, rgb(...), and hsl(...) strings."""
    rc, gc, bc = max(0, min(255, int(r))), max(0, min(255, int(g))), max(0, min(255, int(b)))
    hex_str = f"#{rc:02X}{gc:02X}{bc:02X}" if uppercase_hex else f"#{rc:02x}{gc:02x}{bc:02x}"
    h, l, s = colorsys.rgb_to_hls(rc / 255.0, gc / 255.0, bc / 255.0)
    return {
        "hex": hex_str,
        "rgb": f"rgb({rc}, {gc}, {bc})",
        "hsl": f"hsl({round(h * 360)}, {round(s * 100)}%, {round(l * 100)}%)",
    }


def list_removable_drives() -> list[dict[str, Any]]:
    """Enumerate removable drives with label and capacity without spawning subshells."""
    mask = GetLogicalDrives()
    if not mask:
        return []
    drives: list[dict[str, Any]] = []
    for idx in range(26):
        if not (mask & (1 << idx)):
            continue
        letter = chr(65 + idx)
        root = f"{letter}:\\"
        if GetDriveType(root) != _DRIVE_REMOVABLE:
            continue
        label = (get_volume_label(root) or "").strip()
        space = GetDiskFreeSpaceEx(root)
        free = int(space[0]) if space else 0
        total = int(space[1]) if space else 0
        drives.append(
            {
                "letter": f"{letter}:",
                "root": root,
                "label": label or f"USB Drive ({letter}:)",
                "totalBytes": total,
                "freeBytes": free,
            }
        )
    return drives


def parse_mbn_output(text: str) -> dict[str, Any]:
    """Parse `netsh mbn show interfaces` output into normalized modem state."""
    modem_present = "There are no interfaces" not in text and "Interface name" in text
    state = "disconnected"
    carrier = ""
    network_type = ""
    signal = 0
    if not modem_present:
        return {"modemPresent": False, "connected": False, "carrier": "", "networkType": "", "signal": 0}
    for raw_line in text.splitlines():
        if ":" not in raw_line:
            continue
        key, val = raw_line.split(":", 1)
        k = key.strip().lower()
        v = val.strip()
        if k == "state" and v.lower() == "connected":
            state = "connected"
        elif "provider name" in k and not carrier:
            carrier = v
        elif "data class" in k or "cellular class" in k:
            network_type = v
        elif k == "signal":
            digits = _NON_DIGITS_RE.sub("", v)
            if digits:
                signal = max(0, min(100, int(digits)))
    return {
        "modemPresent": True,
        "connected": state == "connected",
        "carrier": carrier,
        "networkType": network_type,
        "signal": signal,
    }


class LockKeysService(QObject):
    """Tracks Caps Lock, Num Lock, and Scroll Lock states with visibility-gated polling."""

    stateChanged = pyqtSignal()
    settingsChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._caps, self._num, self._scroll = read_lock_states()
        self._active = True
        self._interval_ms = 250
        self._timer = QTimer(self)
        self._timer.timeout.connect(self.refresh)
        self._timer.start(self._interval_ms)

    @qml_property(bool, notify=stateChanged)
    def capsLock(self) -> bool:
        return self._caps

    @qml_property(bool, notify=stateChanged)
    def numLock(self) -> bool:
        return self._num

    @qml_property(bool, notify=stateChanged)
    def scrollLock(self) -> bool:
        return self._scroll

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
                self._timer.start(self._interval_ms)
            else:
                self._timer.stop()

    @pyqtProperty(int, notify=settingsChanged)
    def intervalMs(self) -> int:
        return self._interval_ms

    @intervalMs.setter
    def intervalMs(self, value: int) -> None:
        clamped = max(100, min(5000, int(value)))
        if clamped != self._interval_ms:
            self._interval_ms = clamped
            self.settingsChanged.emit()
            if self._active:
                self._timer.start(clamped)

    @pyqtSlot()
    def refresh(self) -> None:
        caps, num, scroll = read_lock_states()
        if (caps, num, scroll) != (self._caps, self._num, self._scroll):
            self._caps, self._num, self._scroll = caps, num, scroll
            self.stateChanged.emit()

    @pyqtSlot(str)
    def toggleKey(self, key: str) -> None:
        vk = _VK_MAP.get(key.lower())
        if vk is None:
            return
        keybd_event(vk, 0x45, 0, 0)
        keybd_event(vk, 0x45, _KEYEVENTF_KEYUP, 0)
        QTimer.singleShot(25, self.refresh)


class CaffeineService(QObject):
    """Keeps Windows awake via SetThreadExecutionState and restores state on exit."""

    stateChanged = pyqtSignal()
    settingsChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._awake = False
        self._keep_display_on = True
        self._auto_disable_minutes = 0
        self._remaining_seconds = 0
        self._timer = QTimer(self)
        self._timer.setInterval(1000)
        self._timer.timeout.connect(self._tick)
        self.destroyed.connect(self._restore_execution_state)

    def _apply_execution_state(self) -> None:
        if self._awake:
            flags = _ES_CONTINUOUS | _ES_SYSTEM_REQUIRED | (_ES_DISPLAY_REQUIRED if self._keep_display_on else 0)
        else:
            flags = _ES_CONTINUOUS
        SetThreadExecutionState(flags)

    @staticmethod
    def _restore_execution_state() -> None:
        SetThreadExecutionState(_ES_CONTINUOUS)

    def _tick(self) -> None:
        if not self._awake or self._remaining_seconds <= 0:
            self._timer.stop()
            return
        self._remaining_seconds -= 1
        if self._remaining_seconds <= 0:
            self.setAwake(False)
            return
        self.stateChanged.emit()

    @qml_property(bool, notify=stateChanged)
    def awake(self) -> bool:
        return self._awake

    @qml_property(int, notify=stateChanged)
    def remainingSeconds(self) -> int:
        return self._remaining_seconds

    @pyqtProperty(bool, notify=settingsChanged)
    def keepDisplayOn(self) -> bool:
        return self._keep_display_on

    @keepDisplayOn.setter
    def keepDisplayOn(self, value: bool) -> None:
        val = bool(value)
        if val != self._keep_display_on:
            self._keep_display_on = val
            self.settingsChanged.emit()
            if self._awake:
                self._apply_execution_state()

    @pyqtProperty(int, notify=settingsChanged)
    def autoDisableMinutes(self) -> int:
        return self._auto_disable_minutes

    @autoDisableMinutes.setter
    def autoDisableMinutes(self, value: int) -> None:
        clamped = max(0, min(1440, int(value)))
        if clamped != self._auto_disable_minutes:
            self._auto_disable_minutes = clamped
            self.settingsChanged.emit()

    @pyqtSlot(bool)
    def setAwake(self, enabled: bool) -> None:
        val = bool(enabled)
        self._awake = val
        self._apply_execution_state()
        if val and self._auto_disable_minutes > 0:
            self._remaining_seconds = self._auto_disable_minutes * 60
            self._timer.start()
        else:
            self._remaining_seconds = 0
            self._timer.stop()
        self.stateChanged.emit()

    @pyqtSlot()
    def toggle(self) -> None:
        self.setAwake(not self._awake)


class PrivacyService(QObject):
    """Audits active camera and microphone usage via Windows ConsentStore registry keys."""

    dataChanged = pyqtSignal()
    settingsChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._active = True
        self._interval_ms = 3000
        self._camera_apps: list[str] = []
        self._mic_apps: list[str] = []
        self._in_flight = False
        self._timer = QTimer(self)
        self._timer.timeout.connect(self.refresh)
        QTimer.singleShot(0, self._start)

    def _start(self) -> None:
        if sip.isdeleted(self) or not self._active:
            return
        self.refresh()
        self._timer.start(self._interval_ms)

    @qml_property(bool, notify=dataChanged)
    def cameraActive(self) -> bool:
        return bool(self._camera_apps)

    @qml_property(bool, notify=dataChanged)
    def micActive(self) -> bool:
        return bool(self._mic_apps)

    @qml_property("QVariantList", notify=dataChanged)
    def cameraApps(self) -> list[str]:
        return list(self._camera_apps)

    @qml_property("QVariantList", notify=dataChanged)
    def micApps(self) -> list[str]:
        return list(self._mic_apps)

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
                self._timer.start(self._interval_ms)
            else:
                self._timer.stop()

    @pyqtProperty(int, notify=settingsChanged)
    def intervalMs(self) -> int:
        return self._interval_ms

    @intervalMs.setter
    def intervalMs(self, value: int) -> None:
        clamped = max(1000, min(30000, int(value)))
        if clamped != self._interval_ms:
            self._interval_ms = clamped
            self.settingsChanged.emit()
            if self._active:
                self._timer.start(clamped)

    @pyqtSlot()
    def refresh(self) -> None:
        if self._in_flight:
            return
        self._in_flight = True
        run_in_worker(
            lambda: (_scan_consent_apps("webcam"), _scan_consent_apps("microphone")),
            self._on_done,
            "Failed to read camera/microphone consent status",
        )

    def _on_done(self, result: object, error: str) -> None:
        if sip.isdeleted(self):
            return
        self._in_flight = False
        if not error and isinstance(result, tuple):
            cams, mics = result
            if cams != self._camera_apps or mics != self._mic_apps:
                self._camera_apps = list(cams)
                self._mic_apps = list(mics)
                self.dataChanged.emit()


class ClipboardService(QObject):
    """Event-driven Qt clipboard history listener with sensitive-text masking."""

    itemsChanged = pyqtSignal()
    settingsChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._watching = True
        self._max_items = 30
        self._ignore_duplicates = True
        self._mask_sensitive = True
        self._items: list[dict[str, Any]] = []
        self._suppress_next = False
        cb = QGuiApplication.clipboard()
        if cb is not None:
            cb.dataChanged.connect(self._on_clipboard_changed)

    def _on_clipboard_changed(self) -> None:
        if not self._watching or sip.isdeleted(self):
            return
        if self._suppress_next:
            self._suppress_next = False
            return
        cb = QGuiApplication.clipboard()
        text = cb.text() if cb is not None else ""
        self.recordText(text)

    @staticmethod
    def _preview(text: str, mask_sensitive: bool) -> str:
        collapsed = " ".join(text.split())
        if mask_sensitive and _SECRET_RE.search(collapsed):
            return "[masked secret]"
        return collapsed[:120] + ("..." if len(collapsed) > 120 else "")

    def recordText(self, text: str) -> None:
        if not text or not text.strip():
            return
        pinned = False
        items = list(self._items)
        if self._ignore_duplicates:
            for existing in items:
                if existing["text"] == text:
                    pinned = bool(existing["pinned"])
                    items.remove(existing)
                    break
        entry = {
            "text": text,
            "preview": self._preview(text, self._mask_sensitive),
            "pinned": pinned,
        }
        items.insert(0, entry)
        # Preserve pinned items when trimming beyond max_items
        if len(items) > self._max_items:
            kept: list[dict[str, Any]] = []
            unpinned_budget = max(0, self._max_items - sum(1 for x in items if x["pinned"]))
            for item in items:
                if item["pinned"]:
                    kept.append(item)
                elif unpinned_budget > 0:
                    kept.append(item)
                    unpinned_budget -= 1
            items = kept
        self._items = items
        self.itemsChanged.emit()

    @qml_property("QVariantList", notify=itemsChanged)
    def items(self) -> list[dict[str, Any]]:
        return self._items

    @pyqtProperty(bool, notify=settingsChanged)
    def watching(self) -> bool:
        return self._watching

    @watching.setter
    def watching(self, value: bool) -> None:
        val = bool(value)
        if val != self._watching:
            self._watching = val
            self.settingsChanged.emit()

    @pyqtProperty(int, notify=settingsChanged)
    def maxItems(self) -> int:
        return self._max_items

    @maxItems.setter
    def maxItems(self, value: int) -> None:
        clamped = max(1, min(100, int(value)))
        if clamped != self._max_items:
            self._max_items = clamped
            self.settingsChanged.emit()

    @pyqtProperty(bool, notify=settingsChanged)
    def ignoreDuplicates(self) -> bool:
        return self._ignore_duplicates

    @ignoreDuplicates.setter
    def ignoreDuplicates(self, value: bool) -> None:
        val = bool(value)
        if val != self._ignore_duplicates:
            self._ignore_duplicates = val
            self.settingsChanged.emit()

    @pyqtProperty(bool, notify=settingsChanged)
    def maskSensitive(self) -> bool:
        return self._mask_sensitive

    @maskSensitive.setter
    def maskSensitive(self, value: bool) -> None:
        val = bool(value)
        if val != self._mask_sensitive:
            self._mask_sensitive = val
            self.settingsChanged.emit()

    @pyqtSlot(int)
    def copyIndex(self, index: int) -> None:
        if 0 <= index < len(self._items):
            cb = QGuiApplication.clipboard()
            if cb is not None:
                self._suppress_next = True
                cb.setText(str(self._items[index]["text"]))

    @pyqtSlot(int)
    def togglePin(self, index: int) -> None:
        if 0 <= index < len(self._items):
            items = [dict(item) for item in self._items]
            items[index]["pinned"] = not items[index]["pinned"]
            self._items = items
            self.itemsChanged.emit()

    @pyqtSlot(int)
    def removeIndex(self, index: int) -> None:
        if 0 <= index < len(self._items):
            items = list(self._items)
            items.pop(index)
            self._items = items
            self.itemsChanged.emit()

    @pyqtSlot()
    def clearUnpinned(self) -> None:
        filtered = [item for item in self._items if item["pinned"]]
        if len(filtered) != len(self._items):
            self._items = filtered
            self.itemsChanged.emit()

    @pyqtSlot("QVariantList")
    def loadPersisted(self, saved: list[Any]) -> None:
        if not isinstance(saved, list) or self._items:
            return
        loaded: list[dict[str, Any]] = []
        for raw in saved[: self._max_items]:
            if isinstance(raw, dict):
                raw_dict = cast(dict[str, Any], raw)
                text = raw_dict.get("text")
                if isinstance(text, str) and text.strip():
                    loaded.append(
                        {
                            "text": text,
                            "preview": self._preview(text, self._mask_sensitive),
                            "pinned": bool(raw_dict.get("pinned", False)),
                        }
                    )
        if loaded:
            self._items = loaded
            self.itemsChanged.emit()


class ColorPickerService(QObject):
    """On-demand Win32 GDI pixel color sampler and formatter."""

    pickedChanged = pyqtSignal()
    settingsChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._last_hex = "#FFFFFF"
        self._last_rgb = "rgb(255, 255, 255)"
        self._last_hsl = "hsl(0, 0%, 100%)"
        self._uppercase_hex = True
        self._auto_copy = True

    @qml_property(str, notify=pickedChanged)
    def lastHex(self) -> str:
        return self._last_hex

    @qml_property(str, notify=pickedChanged)
    def lastRgb(self) -> str:
        return self._last_rgb

    @qml_property(str, notify=pickedChanged)
    def lastHsl(self) -> str:
        return self._last_hsl

    @pyqtProperty(bool, notify=settingsChanged)
    def uppercaseHex(self) -> bool:
        return self._uppercase_hex

    @uppercaseHex.setter
    def uppercaseHex(self, value: bool) -> None:
        val = bool(value)
        if val != self._uppercase_hex:
            self._uppercase_hex = val
            self.settingsChanged.emit()

    @pyqtProperty(bool, notify=settingsChanged)
    def autoCopy(self) -> bool:
        return self._auto_copy

    @autoCopy.setter
    def autoCopy(self, value: bool) -> None:
        val = bool(value)
        if val != self._auto_copy:
            self._auto_copy = val
            self.settingsChanged.emit()

    @pyqtSlot(str, result=str)
    def pickAtCursor(self, fmt: str = "hex") -> str:
        x, y = GetCursorPos()
        hdc = CreateDisplayDC()
        created = bool(hdc)
        if not created:
            hdc = GetDC(0)
        if not hdc:
            return self._last_hex
        try:
            colorref = GetPixel(hdc, x, y)
        finally:
            if created:
                DeleteDC(hdc)
            else:
                ReleaseDC(0, hdc)
        if colorref == 0xFFFFFFFF:
            return self._last_hex
        r = colorref & 0xFF
        g = (colorref >> 8) & 0xFF
        b = (colorref >> 16) & 0xFF
        return self.setColorRgb(r, g, b, fmt)

    @pyqtSlot(int, int, int, str, result=str)
    def setColorRgb(self, r: int, g: int, b: int, fmt: str = "hex") -> str:
        formatted = format_color_values(r, g, b, self._uppercase_hex)
        self._last_hex = formatted["hex"]
        self._last_rgb = formatted["rgb"]
        self._last_hsl = formatted["hsl"]
        chosen = formatted.get(fmt.lower(), self._last_hex)
        if self._auto_copy:
            cb = QGuiApplication.clipboard()
            if cb is not None:
                cb.setText(chosen)
        self.pickedChanged.emit()
        return chosen


class UsbEjectService(QObject):
    """Enumerates removable drives and runs safe eject verbs off the GUI thread."""

    drivesChanged = pyqtSignal()
    statusChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._drives: list[dict[str, Any]] = []
        self._status = ""
        self._in_flight = False
        QTimer.singleShot(0, self.refresh)

    @qml_property("QVariantList", notify=drivesChanged)
    def drives(self) -> list[dict[str, Any]]:
        return self._drives

    @qml_property(str, notify=statusChanged)
    def status(self) -> str:
        return self._status

    @pyqtSlot()
    def refresh(self) -> None:
        if self._in_flight:
            return
        self._in_flight = True
        run_in_worker(list_removable_drives, self._on_drives, "Failed to list removable drives")

    def _on_drives(self, result: object, error: str) -> None:
        if sip.isdeleted(self):
            return
        self._in_flight = False
        if not error and isinstance(result, list):
            if result != self._drives:
                self._drives = result
                self.drivesChanged.emit()

    @pyqtSlot(str)
    def eject(self, letter: str) -> None:
        clean = letter.strip().rstrip("\\").upper()
        if len(clean) != 2 or clean[1] != ":" or not clean[0].isalpha():
            return
        self._status = f"Ejecting {clean}..."
        self.statusChanged.emit()

        def _do_eject() -> str:
            from core.utils.win32.bindings.ole32 import CoInitialize, CoUninitialize, create_dispatch

            hr = CoInitialize()
            try:
                shell = create_dispatch("Shell.Application")
                item = shell.NameSpace(17).ParseName(f"{clean}\\")
                if item is None:
                    return f"Drive {clean} not found"
                item.InvokeVerb("Eject")
                return f"Ejected {clean}"
            finally:
                if hr >= 0:
                    CoUninitialize()

        def _done(res: object, err: str) -> None:
            if sip.isdeleted(self):
                return
            self._status = err if err else str(res or "")
            self.statusChanged.emit()
            self.refresh()

        run_in_worker(_do_eject, _done, f"Failed to eject {clean}")


class MobileDataService(QObject):
    """Checks cellular modem status via netsh mbn and auto-disables polling if absent."""

    dataChanged = pyqtSignal()
    settingsChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._active = True
        self._interval_ms = 5000
        self._modem_present = False
        self._connected = False
        self._carrier = ""
        self._network_type = ""
        self._signal = 0
        self._in_flight = False
        self._probed = False
        self._timer = QTimer(self)
        self._timer.timeout.connect(self.refresh)
        QTimer.singleShot(0, self.refresh)

    @qml_property(bool, notify=dataChanged)
    def modemPresent(self) -> bool:
        return self._modem_present

    @qml_property(bool, notify=dataChanged)
    def connected(self) -> bool:
        return self._connected

    @qml_property(str, notify=dataChanged)
    def carrier(self) -> str:
        return self._carrier

    @qml_property(str, notify=dataChanged)
    def networkType(self) -> str:
        return self._network_type

    @qml_property(int, notify=dataChanged)
    def signal(self) -> int:
        return self._signal

    @pyqtProperty(bool, notify=settingsChanged)
    def active(self) -> bool:
        return self._active

    @active.setter
    def active(self, value: bool) -> None:
        val = bool(value)
        if val != self._active:
            self._active = val
            self.settingsChanged.emit()
            if val and (not self._probed or self._modem_present):
                self.refresh()
                if self._modem_present:
                    self._timer.start(self._interval_ms)
            else:
                self._timer.stop()

    @pyqtProperty(int, notify=settingsChanged)
    def intervalMs(self) -> int:
        return self._interval_ms

    @intervalMs.setter
    def intervalMs(self, value: int) -> None:
        clamped = max(2000, min(60000, int(value)))
        if clamped != self._interval_ms:
            self._interval_ms = clamped
            self.settingsChanged.emit()
            if self._active and self._modem_present:
                self._timer.start(clamped)

    @staticmethod
    def _query_mbn() -> dict[str, Any]:
        try:
            proc = subprocess.run(
                ["netsh", "mbn", "show", "interfaces"],
                capture_output=True,
                text=True,
                timeout=4,
                creationflags=subprocess.CREATE_NO_WINDOW,
            )
            return parse_mbn_output(proc.stdout or "")
        except OSError, subprocess.SubprocessError:
            return {"modemPresent": False, "connected": False, "carrier": "", "networkType": "", "signal": 0}

    @pyqtSlot()
    def refresh(self) -> None:
        if self._in_flight:
            return
        self._in_flight = True
        run_in_worker(self._query_mbn, self._on_done, "Failed to query mobile broadband interfaces")

    def _on_done(self, result: object, error: str) -> None:
        if sip.isdeleted(self):
            return
        self._in_flight = False
        self._probed = True
        if not error and isinstance(result, dict):
            res_dict = cast(dict[str, Any], result)
            self._modem_present = bool(res_dict.get("modemPresent", False))
            self._connected = bool(res_dict.get("connected", False))
            self._carrier = str(res_dict.get("carrier") or "")
            self._network_type = str(res_dict.get("networkType") or "")
            self._signal = int(res_dict.get("signal") or 0)
            self.dataChanged.emit()
            if self._modem_present and self._active:
                self._timer.start(self._interval_ms)
            else:
                self._timer.stop()
