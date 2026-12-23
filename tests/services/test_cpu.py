import pytest
from PyQt6 import sip
from PyQt6.QtCore import QObject, QUrl, pyqtSignal
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem

from core.qml_types import register_qml_types
from core.services.cpu import monitor as monitor_module
from core.services.cpu.cpu_api import CpuAPI, CpuData, CpuFreq, CpuWorker
from core.services.cpu.monitor import CpuMonitor, cpu_info
from core.widget_files import BUILTIN_WIDGETS_DIR
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait

SAMPLE = CpuData(CpuFreq(3000.0, 0.0, 4000.0), 42.5, [40.0, 45.0], 1, 2)


class FakeWorker(QObject):
    data_ready = pyqtSignal(object)

    def __init__(self) -> None:
        super().__init__()
        self.interval = 0
        self.last: CpuData | None = None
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

    monkeypatch.setattr(monitor_module.CpuWorker, "get_instance", get_instance)
    return worker


def test_the_monitor_publishes_the_workers_data(worker: FakeWorker):
    monitor = CpuMonitor()
    monitor.setProperty("updateInterval", 2000)
    wait(10)
    assert (worker.interval, worker.running) == (2000, True)

    worker.data_ready.emit(SAMPLE)
    assert monitor.property("data") == {
        "cores": {"physical": 1, "total": 2},
        "freq": {"current": 3000.0, "min": 0.0, "max": 4000.0},
        "percent": {"total": 42.5, "core": [40.0, 45.0]},
    }


def test_the_widget_shows_the_usage_and_the_alternate_label(worker: FakeWorker):
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(BUILTIN_WIDGETS_DIR / "Cpu" / "Cpu.qml")))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [error.toString() for error in component.errors()]
    wait(10)

    worker.data_ready.emit(SAMPLE)
    label = find_item(widget, "label")
    assert label is not None
    assert label.property("text") == "43%"

    widget.setProperty("showAlternate", True)
    assert label.property("text") == "CPU: 42.5% | freq: 3000.00 MHz"

    widget.property("settings").setProperty(
        "alternateLabel", "{info[percent][core]:.0f} of {info[cores][total]} at {info[freq][max]} {x}"
    )
    assert label.property("text") == "40 45 of 2 at 4000 {x}"


def test_the_reader_serves_every_widget_and_stops_with_the_last(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch):
    monkeypatch.setattr(CpuAPI, "get_data", lambda: SAMPLE)
    first = CpuMonitor()
    wait(100)
    second = CpuMonitor()
    wait(10)
    assert first.property("data") == second.property("data") == cpu_info(SAMPLE)

    worker = CpuWorker.get_instance(1000)
    worker.release()
    sip.delete(first)
    assert worker.isRunning()
    sip.delete(second)
    assert worker.isFinished()
