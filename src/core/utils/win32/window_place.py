import ctypes
from ctypes import byref
from functools import partial
from typing import override

from PyQt6.QtCore import QEvent, QObject, QRect, QSettings, QTimer
from PyQt6.QtGui import QWindow

from core.utils.win32.bindings.user32 import GetMonitorInfo, GetWindowPlacement, MonitorFromRect, SetWindowPlacement
from core.utils.win32.constants import MONITOR_DEFAULTTONEAREST, SIZE_MAXIMIZED, SW_HIDE, SW_MAXIMIZE, WM_SIZE
from core.utils.win32.structs import RECT, WINDOWPLACEMENT
from core.utils.win32.window_messages import remove_window_message, window_message


def show_in_place(window: QWindow, name: str) -> None:
    hwnd = int(window.winId())
    settings = QSettings("YASB", name)
    saved = settings.value("window/placement")
    if isinstance(saved, QRect) and not saved.isEmpty():
        placement = WINDOWPLACEMENT(length=ctypes.sizeof(WINDOWPLACEMENT), showCmd=SW_HIDE)
        placement.rcNormalPosition = RECT(saved.x(), saved.y(), saved.x() + saved.width(), saved.y() + saved.height())
        # SW_HIDE leaves showing the window to Qt
        SetWindowPlacement(hwnd, byref(placement))
        # Read back with the minimum size the window has at this screen's scale, which can push it past the edge
        GetWindowPlacement(hwnd, byref(placement))
        _fit(placement.rcNormalPosition)
        placement.showCmd = SW_HIDE
        SetWindowPlacement(hwnd, byref(placement))
    window.installEventFilter(_SaveOnClose(window, hwnd, name))
    _keep_normal_position(window, hwnd)
    if settings.value("window/maximized", False, bool):
        window.showMaximized()
    else:
        window.show()


def _fit(rect: RECT) -> None:
    monitor = MonitorFromRect((rect.left, rect.top, rect.right, rect.bottom), MONITOR_DEFAULTTONEAREST)
    info = GetMonitorInfo(monitor) if monitor else None
    if info is None:
        return
    left, top = info.rcMonitor.left, info.rcMonitor.top
    right, bottom = left + info.rcWork.right - info.rcWork.left, top + info.rcWork.bottom - info.rcWork.top
    width, height = min(rect.right - rect.left, right - left), min(rect.bottom - rect.top, bottom - top)
    rect.left, rect.top = max(left, min(rect.left, right - width)), max(top, min(rect.top, bottom - height))
    rect.right, rect.bottom = rect.left + width, rect.top + height


def _keep_normal_position(window: QWindow, hwnd: int) -> None:
    def on_size(target: int, kind: int, _size: int) -> None:
        placement = WINDOWPLACEMENT(length=ctypes.sizeof(WINDOWPLACEMENT))
        if target == hwnd and kind == SIZE_MAXIMIZED and GetWindowPlacement(hwnd, byref(placement)):
            QTimer.singleShot(0, partial(_restore_normal_position, hwnd, placement.rcNormalPosition))

    window_message(WM_SIZE, on_size)
    window.destroyed.connect(partial(remove_window_message, WM_SIZE, on_size))


def _restore_normal_position(hwnd: int, normal: RECT) -> None:
    placement = WINDOWPLACEMENT(length=ctypes.sizeof(WINDOWPLACEMENT))
    if GetWindowPlacement(hwnd, byref(placement)) and bytes(placement.rcNormalPosition) != bytes(normal):
        placement.rcNormalPosition = normal
        SetWindowPlacement(hwnd, byref(placement))


class _SaveOnClose(QObject):
    def __init__(self, window: QWindow, hwnd: int, name: str) -> None:
        super().__init__(window)
        self._window = window
        self._hwnd = hwnd
        self._name = name

    @override
    def eventFilter(self, watched: QObject | None, event: QEvent | None) -> bool:
        if watched is self._window and event is not None and event.type() == QEvent.Type.Close:
            placement = WINDOWPLACEMENT(length=ctypes.sizeof(WINDOWPLACEMENT))
            if GetWindowPlacement(self._hwnd, byref(placement)):
                rect = placement.rcNormalPosition
                settings = QSettings("YASB", self._name)
                settings.setValue(
                    "window/placement", QRect(rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top)
                )
                settings.setValue("window/maximized", placement.showCmd == SW_MAXIMIZE)
        return False
