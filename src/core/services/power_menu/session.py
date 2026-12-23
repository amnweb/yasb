import logging
from collections.abc import Callable

from PyQt6.QtCore import QObject, pyqtSignal, pyqtSlot

from core.services.power_menu.power_commands import PowerOperations
from core.utils.qml import qml_property
from core.utils.win32.bindings.kernel32 import GetTickCount64


class PowerSession(QObject):
    """How long Windows has been running, and the power commands."""

    uptimeChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None):
        super().__init__(parent)
        self._uptime = 0
        operations = PowerOperations()
        self._actions: dict[str, Callable[[], None]] = {
            "lock": operations.lock,
            "signout": operations.signout,
            "sleep": operations.sleep,
            "hibernate": operations.hibernate,
            "restart": operations.restart,
            "shutdown": operations.shutdown,
            "force_restart": operations.force_restart,
            "force_shutdown": operations.force_shutdown,
        }

    # Seconds since Windows started, as of the last refresh()
    @qml_property(int, notify=uptimeChanged)
    def uptime(self) -> int:
        return self._uptime

    @pyqtSlot()
    def refresh(self) -> None:
        self._uptime = GetTickCount64() // 1000
        self.uptimeChanged.emit()

    # lock, signout, sleep, hibernate, restart, shutdown, force_restart or force_shutdown
    @pyqtSlot(str)
    def run(self, action: str) -> None:
        if (command := self._actions.get(action)) is None:
            logging.warning("Power menu: unknown action %r", action)
            return
        command()
