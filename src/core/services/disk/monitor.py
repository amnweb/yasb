from typing import Any

from PyQt6.QtCore import QObject, QTimer, pyqtProperty, pyqtSignal, pyqtSlot

from core.services.disk.disk_api import DiskWorker, Drive
from core.utils.qml import qml_property

MIN_INTERVAL_MS = 1000
MAX_INTERVAL_MS = 60000


def drive_info(drive: Drive) -> dict[str, Any]:
    info = drive._asdict()
    disk = info.pop("disk")
    return {**info, "model": disk.model, "type": disk.type, **disk.sensors._asdict()}


class DiskMonitor(QObject):
    drivesChanged = pyqtSignal()
    updateIntervalChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._update_interval = 5000
        self._drives: list[dict[str, Any]] = []
        self._worker: DiskWorker | None = None

        # QML sets updateInterval after creating the object
        self._start_timer = QTimer(self)
        self._start_timer.setSingleShot(True)
        self._start_timer.setInterval(0)
        self._start_timer.timeout.connect(self._start)
        self._start_timer.start()

    @qml_property("QVariantList", notify=drivesChanged)
    def drives(self) -> list[dict[str, Any]]:
        return self._drives

    def _get_update_interval(self) -> int:
        return self._update_interval

    def _set_update_interval(self, value: int) -> None:
        value = max(MIN_INTERVAL_MS, min(value, MAX_INTERVAL_MS))
        if value == self._update_interval:
            return
        self._update_interval = value
        self.updateIntervalChanged.emit()
        if self._worker is not None:
            self._worker.set_update_interval(value)

    updateInterval = pyqtProperty(int, _get_update_interval, _set_update_interval, notify=updateIntervalChanged)

    def _start(self) -> None:
        self._worker = worker = DiskWorker.get_instance(self._update_interval)
        self.destroyed.connect(lambda: worker.release())
        self._worker.set_update_interval(self._update_interval)
        self._worker.data_ready.connect(self._on_data)
        if (last := self._worker.last) is not None:
            self._on_data(last)

    @pyqtSlot(object)
    def _on_data(self, drives: list[Drive]) -> None:
        self._drives = [drive_info(drive) for drive in drives]
        self.drivesChanged.emit()
