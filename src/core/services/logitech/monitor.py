from typing import Any, override

from PyQt6.QtCore import (
    QAbstractListModel,
    QByteArray,
    QElapsedTimer,
    QModelIndex,
    QObject,
    QPersistentModelIndex,
    Qt,
    QTimer,
    pyqtSignal,
    pyqtSlot,
)

from core.services.logitech.manager import LogitechManager
from core.utils.qml import qml_property

MIN_LOADING_MS = 600

ROLES = ["id", "name", "kind", "connection", "online", "percent", "level", "charging", "full", "voltage", "source"]


class LogitechDeviceList(QAbstractListModel):
    countChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._rows: list[dict[str, Any]] = []

    @override
    def roleNames(self) -> dict[int, QByteArray]:
        return {Qt.ItemDataRole.UserRole + i: QByteArray(name.encode()) for i, name in enumerate(ROLES)}

    @override
    def rowCount(self, parent: QModelIndex | QPersistentModelIndex = QModelIndex()) -> int:
        return 0 if parent.isValid() else len(self._rows)

    @override
    def data(self, index: QModelIndex | QPersistentModelIndex, role: int = Qt.ItemDataRole.DisplayRole) -> Any:
        if not 0 <= index.row() < len(self._rows) or not 0 <= role - Qt.ItemDataRole.UserRole < len(ROLES):
            return None
        return self._rows[index.row()][ROLES[role - Qt.ItemDataRole.UserRole]]

    @qml_property(int, notify=countChanged)
    def count(self) -> int:
        return len(self._rows)

    @property
    def rows(self) -> list[dict[str, Any]]:
        return list(self._rows)

    def update(self, rows: list[dict[str, Any]]) -> None:
        count = len(self._rows)
        wanted = {row["id"] for row in rows}
        for index in reversed(range(len(self._rows))):
            if self._rows[index]["id"] not in wanted:
                self.beginRemoveRows(QModelIndex(), index, index)
                del self._rows[index]
                self.endRemoveRows()
        for index, row in enumerate(rows):
            current = next((i for i in range(index, len(self._rows)) if self._rows[i]["id"] == row["id"]), -1)
            if current == -1:
                self.beginInsertRows(QModelIndex(), index, index)
                self._rows.insert(index, row)
                self.endInsertRows()
                continue
            if current != index:
                self.beginMoveRows(QModelIndex(), current, current, QModelIndex(), index)
                self._rows.insert(index, self._rows.pop(current))
                self.endMoveRows()
            if self._rows[index] != row:
                self._rows[index] = row
                self.dataChanged.emit(self.index(index), self.index(index))
        if len(self._rows) != count:
            self.countChanged.emit()


class LogitechMonitor(QObject):
    loadingChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._devices = LogitechDeviceList(self)
        self._loading = False
        self._since = QElapsedTimer()
        self._done = QTimer(self)
        self._done.setSingleShot(True)
        self._done.timeout.connect(lambda: self._set_loading(False))
        self._manager = LogitechManager.acquire()
        self._manager.devices_changed.connect(self._devices.update)
        self._manager.refresh_finished.connect(self._on_refresh_finished)
        self._devices.update(self._manager.rows)
        manager = self._manager
        self.destroyed.connect(lambda: manager.release())

    # [{id, name, kind, connection, online, percent, level, charging, full, voltage, source}], online first
    @qml_property(QObject, constant=True)
    def devices(self) -> LogitechDeviceList:
        return self._devices

    @qml_property(bool, notify=loadingChanged)
    def loading(self) -> bool:
        return self._loading

    @pyqtSlot()
    def refresh(self) -> None:
        if self._loading:
            return
        self._since.start()
        self._set_loading(True)
        self._manager.refresh()

    def _on_refresh_finished(self) -> None:
        # Also sent for another instance's refresh
        if self._loading and not self._done.isActive():
            self._done.start(max(MIN_LOADING_MS - self._since.elapsed(), 0))

    def _set_loading(self, loading: bool) -> None:
        if loading != self._loading:
            self._loading = loading
            self.loadingChanged.emit()
