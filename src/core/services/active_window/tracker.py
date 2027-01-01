import logging
import os
import re
from functools import lru_cache
from typing import Any

from PyQt6.QtCore import QElapsedTimer, QObject, QTimer, pyqtProperty, pyqtSignal, pyqtSlot

from core.events.win32 import WinEvent
from core.utils.icons.image_provider import window_icon_url
from core.utils.icons.service import IconService
from core.utils.qml import qml_property
from core.utils.win32.aumid import get_aumid_for_window
from core.utils.win32.bindings.user32 import GetForegroundWindow, GetParent
from core.utils.win32.constants import (
    HSHELL_MONITORCHANGED,
    HSHELL_REDRAW,
    HSHELL_RUDEAPPACTIVATED,
    HSHELL_WINDOWACTIVATED,
    HSHELL_WINDOWDESTROYED,
)
from core.utils.win32.event_listener import win_event
from core.utils.win32.shell_hook import shell_event
from core.utils.win32.utils import (
    WindowInfo,
    get_app_name_from_aumid,
    get_app_name_from_pid,
    get_hwnd_info,
    screen_monitor,
)
from settings import APP_BAR_TITLE

CURRENT_PROCESS_ID = os.getpid()
IGNORED_TITLES = frozenset(
    ["", " ", "FolderView", "Program Manager", "python3", "pythonw3", APP_BAR_TITLE, "Search", "Start"]
)
IGNORED_CLASSES = frozenset(
    [
        "WorkerW",
        "TopLevelWindowForOverflowXamlIsland",
        "Shell_TrayWnd",
        "Shell_SecondaryTrayWnd",
        "Windows.UI.Core.CoreWindow",
    ]
)
IGNORED_PROCESSES = frozenset(["SearchHost.exe", "komorebi.exe", "yasb.exe", "Flow.Launcher.exe"])
# Windows whose title changes many times a second, like the Explorer copy dialog
THROTTLED_CLASSES = frozenset(["OperationStatusWindow"])
THROTTLE_MS = 250
CASES = {"lower": str.lower, "upper": str.upper, "title": str.title, "capitalize": str.capitalize}
DISPLAY_SETTINGS = {"label", "alternateLabel", "noWindowLabel", "showAlternate"}


@lru_cache(maxsize=64)
def _compile_rewrite_pattern(pattern: str) -> re.Pattern[str]:
    return re.compile(pattern)


def rewrite_text(text: str, rules: list[dict[str, Any]]) -> str:
    result = text
    for rule in rules:
        pattern, replacement = rule.get("pattern", ""), rule.get("replacement", "")
        if not pattern or not replacement:
            continue
        try:
            compiled = _compile_rewrite_pattern(pattern)
            result, count = compiled.subn(replacement, result)
        except re.error as e:
            logging.warning("Invalid regex pattern '%s': %s", pattern, e)
            continue
        if count and (transform := CASES.get(rule.get("case") or "")) is not None:
            result = transform(result)
    return result


def _setting(kind: type | str, name: str, notify: pyqtSignal) -> pyqtProperty[Any]:
    def get(tracker: ActiveWindowTracker) -> Any:
        return tracker.setting(name)

    def set_(tracker: ActiveWindowTracker, value: Any) -> None:
        tracker.change_setting(name, value)

    return pyqtProperty(kind, get, set_, notify=notify)


class ActiveWindowTracker(QObject):
    settingsChanged = pyqtSignal()
    windowChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None):
        super().__init__(parent)
        self._settings: dict[str, Any] = {
            "screenName": "",
            "monitorExclusive": True,
            "label": "{win[title]}",
            "alternateLabel": "[class_name='{win[class_name]}' exe='{win[process][name]}' hwnd={win[hwnd]}]",
            "noWindowLabel": "",
            "showAlternate": False,
            "maxLength": 0,
            "ellipsis": "...",
            "rewrite": [],
            "ignoreTitles": [],
            "ignoreClasses": [],
            "ignoreProcesses": [],
        }
        self._win_info: WindowInfo | None = None
        self._text = ""
        # By process id, or by AUMID for UWP apps, whose frames all belong to ApplicationFrameHost.exe
        self._app_names: dict[int | str, str] = {}

        self._throttled_hwnd = 0
        self._last_update = QElapsedTimer()
        self._last_update.start()
        self._throttle_timer = QTimer(self)
        self._throttle_timer.setSingleShot(True)
        self._throttle_timer.timeout.connect(self._update_throttled)

        # Settings arrive one by one while QML creates the object, so the window is looked at once after
        self._evaluate_timer = QTimer(self)
        self._evaluate_timer.setSingleShot(True)
        self._evaluate_timer.setInterval(0)
        self._evaluate_timer.timeout.connect(self._evaluate_foreground)
        self._evaluate_timer.start()

        shell_event(HSHELL_WINDOWACTIVATED).connect(self._on_focus_change)
        shell_event(HSHELL_RUDEAPPACTIVATED).connect(self._on_focus_change)
        shell_event(HSHELL_REDRAW).connect(self._on_name_change)
        shell_event(HSHELL_WINDOWDESTROYED).connect(self._on_window_gone)
        shell_event(HSHELL_MONITORCHANGED).connect(self._on_monitor_changed)
        win_event(WinEvent.EventSystemMoveSizeEnd).connect(self._on_focus_change)
        # Minimizing the only window on screen hands the focus to the desktop, which the shell does not report
        win_event(WinEvent.EventSystemMinimizeStart).connect(self._on_window_gone)
        win_event(WinEvent.EventSystemMinimizeEnd).connect(self._on_focus_change)
        # Window managers such as komorebi, and virtual desktops, cloak the windows they hide. Switching to an empty
        # workspace then focuses the desktop, which has no title and is passed over, so the hidden window would stay
        win_event(WinEvent.EventObjectCloaked).connect(self._on_window_gone)
        IconService.instance().icons_changed.connect(self._on_icons_changed)

    def setting(self, name: str) -> Any:
        return self._settings[name]

    def change_setting(self, name: str, value: Any) -> None:
        if self._settings[name] == value:
            return
        self._settings[name] = value
        self.settingsChanged.emit()
        if name in DISPLAY_SETTINGS:
            self._show(self._win_info)
        else:
            self._evaluate_timer.start()

    screenName = _setting(str, "screenName", settingsChanged)
    monitorExclusive = _setting(bool, "monitorExclusive", settingsChanged)
    label = _setting(str, "label", settingsChanged)
    alternateLabel = _setting(str, "alternateLabel", settingsChanged)
    noWindowLabel = _setting(str, "noWindowLabel", settingsChanged)
    showAlternate = _setting(bool, "showAlternate", settingsChanged)
    maxLength = _setting(int, "maxLength", settingsChanged)
    ellipsis = _setting(str, "ellipsis", settingsChanged)
    rewrite = _setting("QVariantList", "rewrite", settingsChanged)
    ignoreTitles = _setting("QStringList", "ignoreTitles", settingsChanged)
    ignoreClasses = _setting("QStringList", "ignoreClasses", settingsChanged)
    ignoreProcesses = _setting("QStringList", "ignoreProcesses", settingsChanged)

    @qml_property(bool, notify=windowChanged)
    def hasWindow(self) -> bool:
        return self._win_info is not None

    @qml_property(str, notify=windowChanged)
    def text(self) -> str:
        return self._text

    @qml_property(str, notify=windowChanged)
    def icon(self) -> str:
        return window_icon_url(self._win_info["hwnd"], IconService.instance().revision) if self._win_info else ""

    @qml_property("QVariantMap", notify=windowChanged)
    def window(self) -> dict[str, Any]:
        info = self._win_info
        if info is None:
            return {}
        process = info["process"]
        return {
            "hwnd": info["hwnd"],
            "title": info["title"],
            "class_name": info["class_name"] or "",
            "process": {"name": process["name"] or "", "pid": process["pid"], "path": process["path"] or ""},
            "app_name": info.get("app_name", ""),
            "monitor": info["monitor_info"]["device"],
        }

    @pyqtSlot()
    def toggleLabel(self) -> None:
        self.change_setting("showAlternate", not self.setting("showAlternate"))

    def _evaluate_foreground(self) -> None:
        hwnd = GetForegroundWindow()
        if hwnd:
            self._on_focus_change(hwnd)
        elif self._win_info is None:
            self._show(None)

    def _show(self, win_info: WindowInfo | None) -> None:
        self._win_info = win_info
        template = self.setting("alternateLabel") if self.setting("showAlternate") else self.setting("label")
        if win_info is None:
            self._text = self.setting("noWindowLabel")
        else:
            try:
                self._text = template.format(win=win_info)
            except Exception:
                self._text = template
        self.windowChanged.emit()

    @pyqtSlot(int)
    @pyqtSlot(int, object)
    def _on_focus_change(self, hwnd: int, _event: WinEvent | None = None) -> None:
        win_info = get_hwnd_info(hwnd) if hwnd else None
        if (
            not win_info
            or not win_info["title"]
            or win_info["title"] == APP_BAR_TITLE
            or win_info["process"]["pid"] == CURRENT_PROCESS_ID
        ):
            return
        screen_name = self.setting("screenName")
        if self.setting("monitorExclusive") and screen_name and win_info["monitor_hwnd"] != screen_monitor(screen_name):
            self._show(None)
        else:
            self._update_window(hwnd, win_info)
        if win_info["title"] in IGNORED_TITLES:
            self._show(None)

    def _app_name(self, hwnd: int, win_info: WindowInfo) -> str:
        """Name of the app owning the window. A UWP app's frame belongs to ApplicationFrameHost.exe, but carries the
        app's AUMID from the moment the shell reports it, before the app's own window is attached inside it."""
        process = win_info["process"]
        aumid = get_aumid_for_window(hwnd) if win_info["class_name"] == "ApplicationFrameWindow" else None
        key = aumid or process["pid"]
        name = self._app_names.get(key)
        if name is None:
            name = (
                (get_app_name_from_aumid(aumid) if aumid else None)
                or get_app_name_from_pid(process["pid"])
                or process["name"]
                or win_info["title"]
            )
            self._app_names[key] = name
        return name

    def _update_window(self, hwnd: int, win_info: WindowInfo) -> None:
        try:
            if hwnd != GetForegroundWindow():
                return
            app_name = self._app_name(hwnd, win_info)
            win_info["app_name"] = app_name
            title, class_name, process = win_info["title"], win_info["class_name"], win_info["process"]
            title_stripped = title.strip()
            if (
                title_stripped in IGNORED_TITLES
                or title_stripped in self.setting("ignoreTitles")
                or class_name in IGNORED_CLASSES
                or class_name in self.setting("ignoreClasses")
                or process["name"] in IGNORED_PROCESSES
                or process["name"] in self.setting("ignoreProcesses")
            ):
                return

            rules = self.setting("rewrite")
            win_info["title"] = rewrite_text(title, rules)
            if process["name"]:
                process["name"] = rewrite_text(process["name"], rules)
            win_info["app_name"] = rewrite_text(app_name, rules)
            max_length = self.setting("maxLength")
            if max_length > 0 and len(win_info["title"]) > max_length:
                win_info["title"] = win_info["title"][:max_length] + self.setting("ellipsis")
            self._show(win_info)
        except Exception:
            logging.exception("Failed to update the active window for HWND %s", hwnd)

    @pyqtSlot(int)
    def _on_name_change(self, hwnd: int) -> None:
        if self._win_info is None or hwnd != self._win_info["hwnd"]:
            return
        if self._win_info["class_name"] in THROTTLED_CLASSES and self._last_update.elapsed() < THROTTLE_MS:
            self._throttled_hwnd = hwnd
            if not self._throttle_timer.isActive():
                self._throttle_timer.start(max(50, THROTTLE_MS - self._last_update.elapsed()))
            return
        self._on_focus_change(hwnd)
        self._last_update.restart()

    def _update_throttled(self) -> None:
        if self._throttled_hwnd:
            hwnd, self._throttled_hwnd = self._throttled_hwnd, 0
            self._on_focus_change(hwnd)
            self._last_update.restart()

    @pyqtSlot(int)
    @pyqtSlot(int, object)
    def _on_window_gone(self, hwnd: int, _event: WinEvent | None = None) -> None:
        if self._win_info is None or hwnd != self._win_info["hwnd"]:
            return
        try:
            if GetParent(hwnd):
                return
            foreground = GetForegroundWindow()
            if foreground and foreground != hwnd:
                info = get_hwnd_info(foreground)
                if info and info["title"] and info["process"]["pid"] != CURRENT_PROCESS_ID:
                    self._on_focus_change(foreground)
                    return
        except Exception:
            logging.exception("Failed handling the window %s going away", hwnd)
        self._show(None)

    @pyqtSlot(int)
    def _on_monitor_changed(self, hwnd: int) -> None:
        # Window managers such as komorebi move the window in front to another monitor without changing the focus,
        # so only the shell says so
        if self.setting("monitorExclusive") and hwnd and hwnd == GetForegroundWindow():
            self._on_focus_change(hwnd)

    def _on_icons_changed(self) -> None:
        if self._win_info is not None:
            self.windowChanged.emit()
