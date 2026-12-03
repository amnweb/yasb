import logging

from PyQt6.QtCore import QCoreApplication, QObject, pyqtBoundSignal, pyqtSignal
from PyQt6.QtGui import QGuiApplication, QWindow

from core.utils.win32.bindings.user32 import DeregisterShellHookWindow, RegisterShellHookWindow, RegisterWindowMessage
from core.utils.win32.window_messages import window_message


class _ShellSignal(QObject):
    triggered = pyqtSignal(int)


class _ShellHook:
    def __init__(self) -> None:
        self.signals: dict[int, _ShellSignal] = {}
        self.hwnd = 0
        self._window: QWindow | None = None
        # Only a real window gets the messages, not the offscreen one the tests use
        if QGuiApplication.platformName() != "windows":
            return
        self._window = QWindow()
        hwnd = int(self._window.winId())
        message = RegisterWindowMessage("SHELLHOOK")
        if message and RegisterShellHookWindow(hwnd):
            self.hwnd = hwnd
            # The shell posts it, so it would come twice without stop
            window_message(message, self.receive, stop=True)
        else:
            logging.error("Could not register for the shell's messages")

    def receive(self, hwnd: int, code: int, window: int) -> None:
        if hwnd == self.hwnd and (signal := self.signals.get(code)) is not None:
            signal.triggered.emit(window)

    def stop(self) -> None:
        if self.hwnd:
            DeregisterShellHookWindow(self.hwnd)
            self.hwnd = 0


_hook: _ShellHook | None = None


def shell_event(code: int) -> pyqtBoundSignal:
    """The signal for one HSHELL_* message, with the window it is about. Its object lives as long as the app, and Qt
    drops a connection when its receiver is destroyed."""
    global _hook
    if _hook is None:
        _hook = _ShellHook()
        app = QCoreApplication.instance()
        if app is not None:
            app.aboutToQuit.connect(_hook.stop)
    if code not in _hook.signals:
        _hook.signals[code] = _ShellSignal()
    return _hook.signals[code].triggered
