import logging
from collections import OrderedDict

from PyQt6.QtCore import QObject, QTimer, pyqtProperty, pyqtSignal, pyqtSlot

from core.events.win32 import WinEvent
from core.services.active_window.tracker import (
    CURRENT_PROCESS_ID,
    IGNORED_CLASSES,
    IGNORED_PROCESSES,
    IGNORED_TITLES,
)
from core.utils.qml import qml_property
from core.utils.win32.bindings.user32 import GetForegroundWindow, GetParent
from core.utils.win32.constants import (
    HSHELL_MONITORCHANGED,
    HSHELL_RUDEAPPACTIVATED,
    HSHELL_WINDOWACTIVATED,
    HSHELL_WINDOWDESTROYED,
)
from core.utils.win32.event_listener import win_event
from core.utils.win32.shell_hook import shell_event
from core.utils.win32.utils import get_app_name_from_pid, get_hwnd_info, is_window_maximized, screen_monitor
from core.utils.win32.window_actions import (
    close_application,
    maximize_window,
    minimize_window,
    restore_window,
    set_foreground,
)
from settings import APP_BAR_TITLE


class WindowControls(QObject):
    """Tracks the active foreground window's maximized state and runs minimize/maximize/restore/close actions."""

    settingsChanged = pyqtSignal()
    windowChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._screen_name = ""
        self._monitor_exclusive = True
        self._hwnd = 0
        self._maximized = False
        self._pid = 0
        self._process_name = ""
        self._title = ""
        self._app_name: str | None = ""
        self._app_names: OrderedDict[tuple[int, str], str] = OrderedDict()

        self._evaluate_timer = QTimer(self)
        self._evaluate_timer.setSingleShot(True)
        self._evaluate_timer.setInterval(0)
        self._evaluate_timer.timeout.connect(self._evaluate_foreground)
        self._evaluate_timer.start()

        shell_event(HSHELL_WINDOWACTIVATED).connect(self._on_focus_change)
        shell_event(HSHELL_RUDEAPPACTIVATED).connect(self._on_focus_change)
        shell_event(HSHELL_WINDOWDESTROYED).connect(self._on_window_gone)
        shell_event(HSHELL_MONITORCHANGED).connect(self._on_monitor_changed)
        win_event(WinEvent.EventSystemMoveSizeEnd).connect(self._on_window_state_change)
        win_event(WinEvent.EventObjectLocationChange).connect(self._on_window_state_change)
        win_event(WinEvent.EventSystemMinimizeStart).connect(self._on_window_gone)
        win_event(WinEvent.EventSystemMinimizeEnd).connect(self._on_focus_change)
        win_event(WinEvent.EventObjectCloaked).connect(self._on_window_gone)

    @pyqtProperty(str, notify=settingsChanged)
    def screenName(self) -> str:
        return self._screen_name

    @screenName.setter
    def screenName(self, value: str) -> None:
        if value != self._screen_name:
            self._screen_name = value
            self.settingsChanged.emit()
            self._evaluate_timer.start()

    @pyqtProperty(bool, notify=settingsChanged)
    def monitorExclusive(self) -> bool:
        return self._monitor_exclusive

    @monitorExclusive.setter
    def monitorExclusive(self, value: bool) -> None:
        if value != self._monitor_exclusive:
            self._monitor_exclusive = value
            self.settingsChanged.emit()
            self._evaluate_timer.start()

    @qml_property(bool, notify=windowChanged)
    def hasWindow(self) -> bool:
        return self._hwnd != 0

    @qml_property(int, notify=windowChanged)
    def hwnd(self) -> int:
        return self._hwnd

    @qml_property(bool, notify=windowChanged)
    def maximized(self) -> bool:
        return self._maximized

    @qml_property(str, notify=windowChanged)
    def appName(self) -> str:
        if not self._hwnd:
            return ""
        if self._app_name is None:
            self._app_name = self._resolve_app_name(self._pid, self._process_name, self._title)
        return self._app_name

    @pyqtSlot()
    def minimize(self) -> None:
        if self._hwnd:
            minimize_window(self._hwnd)

    @pyqtSlot()
    def maximize(self) -> None:
        if not self._hwnd:
            return
        set_foreground(self._hwnd)
        if self._maximized:
            restore_window(self._hwnd)
        else:
            maximize_window(self._hwnd)
        self._sync_maximized()

    @pyqtSlot()
    def restore(self) -> None:
        if not self._hwnd:
            return
        set_foreground(self._hwnd)
        restore_window(self._hwnd)
        self._sync_maximized()

    @pyqtSlot()
    def close(self) -> None:
        if self._hwnd:
            close_application(self._hwnd)

    def _set_state(self, hwnd: int, maximized: bool, pid: int, process_name: str, title: str) -> None:
        changed = (hwnd, maximized, pid, process_name) != (
            self._hwnd,
            self._maximized,
            self._pid,
            self._process_name,
        ) or (pid == 0 and title != self._title)
        if changed:
            self._hwnd = hwnd
            self._maximized = maximized
            self._pid = pid
            self._process_name = process_name
            self._title = title
            self._app_name = None if hwnd else ""
            self.windowChanged.emit()

    def _clear(self) -> None:
        self._set_state(0, False, 0, "", "")

    @staticmethod
    def _query_maximized(hwnd: int) -> bool:
        try:
            return is_window_maximized(hwnd)
        except OSError:
            return False

    def _sync_maximized(self) -> None:
        if self._hwnd:
            maximized = self._query_maximized(self._hwnd)
            if maximized != self._maximized:
                self._maximized = maximized
                self.windowChanged.emit()

    def _resolve_app_name(self, pid: int, process_name: str, title: str) -> str:
        if pid:
            cache_key = (pid, process_name)
            if cache_key in self._app_names:
                self._app_names.move_to_end(cache_key)
                return self._app_names[cache_key]
        name = (get_app_name_from_pid(pid) if pid else None) or process_name or title
        if pid:
            self._app_names[(pid, process_name)] = name
            if len(self._app_names) > 128:
                self._app_names.popitem(last=False)
        return name

    def _evaluate_foreground(self) -> None:
        hwnd = GetForegroundWindow()
        if hwnd:
            self._on_focus_change(hwnd)
        else:
            self._clear()

    @pyqtSlot(int)
    @pyqtSlot(int, object)
    def _on_focus_change(self, hwnd: int, _event: WinEvent | None = None) -> None:
        if not hwnd:
            self._clear()
            return
        win_info = get_hwnd_info(hwnd)
        if not win_info:
            self._clear()
            return
        process = win_info["process"]
        pid = process["pid"]
        title = win_info["title"] or ""
        if pid == CURRENT_PROCESS_ID or title == APP_BAR_TITLE:
            return

        title_stripped = title.strip()
        class_name = win_info["class_name"] or ""
        process_name = process["name"] or ""
        if title_stripped in IGNORED_TITLES or class_name in IGNORED_CLASSES or process_name in IGNORED_PROCESSES:
            self._clear()
            return

        if (
            self._monitor_exclusive
            and self._screen_name
            and win_info["monitor_hwnd"] != screen_monitor(self._screen_name)
        ):
            self._clear()
            return

        maximized = self._query_maximized(hwnd)
        self._set_state(hwnd, maximized, pid, process_name, title_stripped)

    @pyqtSlot(int, object)
    def _on_window_state_change(self, hwnd: int, _event: WinEvent | None = None) -> None:
        if self._hwnd and hwnd == self._hwnd:
            self._sync_maximized()

    @pyqtSlot(int)
    @pyqtSlot(int, object)
    def _on_window_gone(self, hwnd: int, _event: WinEvent | None = None) -> None:
        if not self._hwnd or hwnd != self._hwnd:
            return
        try:
            if GetParent(hwnd):
                return
            foreground = GetForegroundWindow()
            if foreground and foreground != hwnd:
                self._on_focus_change(foreground)
                if self._hwnd != hwnd:
                    return
        except Exception:
            logging.exception("Failed handling the window %s going away", hwnd)
        self._clear()

    @pyqtSlot(int)
    def _on_monitor_changed(self, hwnd: int) -> None:
        if self._monitor_exclusive and hwnd and hwnd == GetForegroundWindow():
            self._on_focus_change(hwnd)
