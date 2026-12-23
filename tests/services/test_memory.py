import pytest
from PyQt6 import sip
from PyQt6.QtCore import QObject, QUrl, pyqtSignal
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem

from core.qml_types import register_qml_types
from core.services.memory import monitor as monitor_module
from core.services.memory.memory_api import MemoryAPI, MemoryData, MemoryWorker, SwapMemory, VirtualMemory
from core.services.memory.monitor import MemoryMonitor, memory_info
from core.widget_files import BUILTIN_WIDGETS_DIR
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait

GIB = 1024**3
SAMPLE = MemoryData(
    VirtualMemory(16 * GIB, 8 * GIB, 50.0, 8 * GIB, 8 * GIB), SwapMemory(4 * GIB, GIB // 2, 3 * GIB, 12.5), GIB
)


class FakeWorker(QObject):
    data_ready = pyqtSignal(object)

    def __init__(self) -> None:
        super().__init__()
        self.interval = 0
        self.last: MemoryData | None = None
        self.running = False

    def set_update_interval(self, update_interval: int) -> None:
        self.interval = update_interval

    def isRunning(self) -> bool:
        return self.running

    def start(self) -> None:
        self.running = True

    def release(self) -> None:
        pass


@pytest.fixture
def worker(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch) -> FakeWorker:
    worker = FakeWorker()

    def get_instance(_update_interval: int) -> FakeWorker:
        return worker

    monkeypatch.setattr(monitor_module.MemoryWorker, "get_instance", get_instance)
    return worker


def test_the_monitor_publishes_the_workers_data(worker: FakeWorker):
    monitor = MemoryMonitor()
    wait(10)
    assert (worker.interval, worker.running) == (5000, True)

    worker.data_ready.emit(SAMPLE)
    data = monitor.property("data")
    assert data["virtual"]["used"] == 8 * GIB
    assert data["swap"]["percent"] == 12.5
    assert data["cached_bytes"] == GIB


def test_the_widget_shows_the_memory_use_and_the_alternate_label(worker: FakeWorker):
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(BUILTIN_WIDGETS_DIR / "Memory" / "Memory.qml")))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [error.toString() for error in component.errors()]
    wait(10)

    worker.data_ready.emit(SAMPLE)
    label = find_item(widget, "label")
    assert label is not None
    assert label.property("text") == "50%"

    widget.setProperty("showAlternate", True)
    assert label.property("text") == "8.0G/16.0G"

    widget.property("settings").setProperty(
        "alternateLabel", "{virtual_mem_outof} {swap_mem_percent} {virtual_mem_total:.0f} {virtual_mem_cached} {x}"
    )
    assert label.property("text") == "8.0G / 16.0G 12.5 16G 1.0G {x}"


def test_the_reader_serves_every_widget_and_stops_with_the_last(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch):
    monkeypatch.setattr(MemoryAPI, "get_data", lambda: SAMPLE)
    first = MemoryMonitor()
    wait(100)
    second = MemoryMonitor()
    wait(10)
    assert first.property("data") == second.property("data") == memory_info(SAMPLE)

    worker = MemoryWorker.get_instance(5000)
    worker.release()
    sip.delete(first)
    assert worker.isRunning()
    sip.delete(second)
    assert worker.isFinished()
