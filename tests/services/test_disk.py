import os
import threading
from collections.abc import Callable, Iterator

import pytest
from PyQt6 import sip
from PyQt6.QtCore import Q_ARG, QMetaObject, QObject, QUrl, pyqtSignal
from PyQt6.QtGui import QColor, QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine, QQmlError
from PyQt6.QtQuick import QQuickItem

from core.qml_types import register_qml_types
from core.services.disk import disk_api
from core.services.disk import monitor as monitor_module
from core.services.disk.disk_api import Disk, DiskReader, Drive, Sensors
from core.services.disk.monitor import DiskMonitor, drive_info
from core.utils.win32.constants import BUS_TYPE_NVME, BUS_TYPE_USB
from core.utils.win32.structs import (
    STORAGE_DEVICE_DESCRIPTOR,
    STORAGE_TEMPERATURE_DATA_DESCRIPTOR,
    STORAGE_TEMPERATURE_INFO,
)
from core.widget_files import BUILTIN_WIDGETS_DIR
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait

GIB = 1024**3
SYSTEM = Drive(
    letter="C",
    name="System",
    removable=False,
    total=200 * GIB,
    used=100 * GIB,
    free=100 * GIB,
    percent=50.0,
    read=1.5 * 1024**2,
    write=0.0,
    disk=Disk("Fast 1000", "NVMe", Sensors(temperature=38, temperature_limit=75, health=96)),
)
STICK = Drive(
    letter="E",
    name="",
    removable=True,
    total=10 * GIB,
    used=int(9.5 * GIB),
    free=GIB // 2,
    percent=95.0,
    read=0.0,
    write=0.0,
    disk=Disk("Stick", "USB"),
)


def descriptor(vendor: bytes, product: bytes, bus: int) -> bytes:
    size = STORAGE_DEVICE_DESCRIPTOR.RawDeviceProperties.offset
    header = STORAGE_DEVICE_DESCRIPTOR(
        VendorIdOffset=size if vendor else 0, ProductIdOffset=size + len(vendor) + 1, BusType=bus
    )
    return bytes(header)[:size] + vendor + b"\0" + product + b"\0\0\0\0"


def temperature(value: int, warning: int) -> bytes:
    data = STORAGE_TEMPERATURE_DATA_DESCRIPTOR(WarningTemperature=warning, InfoCount=1)
    data.TemperatureInfo[0] = STORAGE_TEMPERATURE_INFO(Temperature=value)
    return bytes(data)


def test_the_model_has_the_vendor_when_the_disk_gives_one():
    assert disk_api.parse_model(descriptor(b"", b"Fast 1000  ", BUS_TYPE_NVME)) == ("Fast 1000", BUS_TYPE_NVME)
    assert disk_api.parse_model(descriptor(b"Acme    ", b"Stick", BUS_TYPE_USB)) == ("Acme Stick", BUS_TYPE_USB)
    assert disk_api.parse_model(b"") == ("", 0)


def test_the_temperature_is_unknown_when_not_reported():
    assert disk_api.parse_temperature(temperature(38, 75)) == (38, 75)
    assert disk_api.parse_temperature(temperature(38, -0x8000)) == (38, -1)
    assert disk_api.parse_temperature(temperature(-0x8000, 75)) == (-1, -1)
    assert disk_api.parse_temperature(b"") == (-1, -1)


def test_the_temperature_comes_from_smart():
    table = bytearray(512)
    table[2] = 9
    table[14] = 194
    table[19] = 26
    table[511] = -sum(table) & 0xFF
    assert disk_api.parse_smart_temperature(bytes(table)) == 26
    table[19] = 27
    assert disk_api.parse_smart_temperature(bytes(table)) == -1
    assert disk_api.parse_smart_temperature(bytes(512)) == -1
    assert disk_api.parse_smart_temperature(b"") == -1


def test_the_health_is_unknown_when_not_reported():
    log = bytes([0, 0, 0, 100, 10, 44]).ljust(512, b"\0")
    assert disk_api.parse_nvme_health(log) == 56
    assert disk_api.parse_nvme_health(bytes([0, 0, 0, 100, 10, 130]).ljust(512, b"\0")) == 0
    assert disk_api.parse_nvme_health(b"") == -1

    page = bytes([1, 0, 7, 0, 0, 0, 0, 0, 21, 0, 0, 0, 0, 0, 0])
    assert disk_api.parse_ata_health((page + b"\xc0").ljust(512, b"\0")) == 79
    assert disk_api.parse_ata_health((page + b"\x80").ljust(512, b"\0")) == -1
    assert disk_api.parse_ata_health(bytes(512)) == -1


def test_the_reader_lists_the_system_drive():
    reader = DiskReader()
    drives = {drive.letter: drive for drive in reader.read()}
    reader.close()
    system = drives[os.environ["SystemDrive"][0]]
    assert system.total == system.used + system.free
    assert 0 < system.percent <= 100


class FakeWorker(QObject):
    data_ready = pyqtSignal(object)

    def __init__(self) -> None:
        super().__init__()
        self.interval = 0
        self.last: list[Drive] | None = None

    def set_update_interval(self, update_interval: int) -> None:
        self.interval = update_interval

    def release(self) -> None:
        pass


@pytest.fixture
def worker(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch) -> FakeWorker:
    worker = FakeWorker()

    def get_instance(_update_interval: int) -> FakeWorker:
        return worker

    monkeypatch.setattr(monitor_module.DiskWorker, "get_instance", get_instance)
    return worker


@pytest.fixture
def widget(worker: FakeWorker) -> Iterator[tuple[QQuickItem, list[str]]]:
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []

    def collect(errors: list[QQmlError]) -> None:
        warnings.extend(error.toString() for error in errors)

    engine.warnings.connect(collect)
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(BUILTIN_WIDGETS_DIR / "Disk" / "Disk.qml")))
    item = create_with_bar(component)
    assert isinstance(item, QQuickItem), [error.toString() for error in component.errors()]
    wait(10)
    yield item, warnings
    item.deleteLater()


def test_the_monitor_publishes_each_drive_with_its_disk(worker: FakeWorker):
    monitor = DiskMonitor()
    wait(10)
    assert worker.interval == 5000

    worker.data_ready.emit([SYSTEM, STICK])
    system, stick = monitor.property("drives")
    assert (system["letter"], system["model"], system["type"]) == ("C", "Fast 1000", "NVMe")
    assert (system["temperature"], system["temperature_limit"], system["health"]) == (38, 75, 96)
    assert (stick["removable"], stick["temperature"], stick["health"]) == (True, -1, -1)


def test_a_new_monitor_gets_the_last_reading(worker: FakeWorker):
    worker.last = [SYSTEM]
    monitor = DiskMonitor()
    wait(10)
    assert [drive["letter"] for drive in monitor.property("drives")] == ["C"]


def test_the_bar_shows_the_chosen_drive(worker: FakeWorker, widget: tuple[QQuickItem, list[str]]):
    item, warnings = widget
    label = find_item(item, "label")
    assert label is not None
    assert label.property("text") == ""

    worker.data_ready.emit([SYSTEM, STICK])
    assert label.property("text") == "50%"
    item.setProperty("showAlternate", True)
    assert label.property("text") == "100.0G/200.0G"

    settings = item.property("settings")
    settings.setProperty("alternateLabel", "{letter} {name} {percent} {read} {write} {temperature} {health} {type} {x}")
    assert label.property("text") == "C System 50 1.5M 0B 38 96 NVMe {x}"

    settings.setProperty("drive", "e:")
    assert label.property("text") == "E  95 0B 0B ? ? USB {x}"
    assert label.property("color") == QColor(settings.property("fullColor"))

    settings.setProperty("drive", "Z")
    assert label.property("text") == ""
    assert warnings == []


def _rows(drives: QObject) -> list[tuple[list[str], bool]]:
    rows = drives.parent()
    assert isinstance(rows, QQuickItem)
    return [
        (
            [
                text.property("text")
                for name in ("icon", "name", "space", "temperature")
                if (text := find_item(row, name))
            ],
            row.property("current"),
        )
        for row in rows.childItems()
        if row.property("current") is not None
    ]


def test_the_popup_lists_the_drives(worker: FakeWorker, widget: tuple[QQuickItem, list[str]]):
    item, warnings = widget
    popup = item.findChild(QObject, "popup")
    assert popup is not None
    drives = popup.findChild(QObject, "drives")
    assert drives is not None
    worker.data_ready.emit([SYSTEM, STICK])
    surface = popup.property("backdropItem")
    main = [find_item(surface, name) for name in ("mainName", "mainFree", "mainPercent")]
    assert [text.property("text") for text in main if text is not None] == ["System (C:)", "100 GB", "50%"]
    health = find_item(surface, "mainHealth")
    assert health is not None
    assert health.property("value") == "96%"

    assert _rows(drives) == [
        (["\ueda2", "System (C:)", "100 GB free", "38°C"], True),
        (["\ue88e", "USB drive (E:)", "512 MB free", ""], False),
    ]

    for read in range(1, 5):
        worker.data_ready.emit([SYSTEM._replace(read=read), STICK])
    assert [speed["read"] for speed in item.property("speeds").toVariant()] == [SYSTEM.read, 1, 2, 3, 4]
    settings = item.property("settings")
    settings.setProperty("drive", "E")
    assert [speed["read"] for speed in item.property("speeds").toVariant()] == [STICK.read] * 5
    assert [text.property("text") for text in main if text is not None] == ["USB drive (E:)", "512 MB", "95%"]
    assert [current for _, current in _rows(drives)] == [False, True]
    settings.setProperty("hiddenDrives", ["e:"])
    rows = drives.parent()
    assert isinstance(rows, QQuickItem)
    assert drives.property("count") == 1 and not rows.isVisible()
    assert [text.property("text") for text in main if text is not None] == ["System (C:)", "100 GB", "50%"]
    settings.setProperty("hiddenDrives", ["C", "e:"])
    assert warnings == []


def _until(condition: Callable[[], bool]) -> bool:
    for _ in range(200):
        if condition():
            return True
        wait(10)
    return False


def _turn(item: QQuickItem, delta: float) -> None:
    QMetaObject.invokeMethod(item, "turn", Q_ARG(float, delta))


def test_the_wheel_turns_the_popup_to_another_drive_until_it_closes(
    worker: FakeWorker, widget: tuple[QQuickItem, list[str]]
):
    item, warnings = widget
    popup = item.findChild(QObject, "popup")
    assert popup is not None
    drives = popup.findChild(QObject, "drives")
    assert drives is not None
    worker.data_ready.emit([SYSTEM, STICK])
    name = find_item(popup.property("backdropItem"), "mainName")
    assert name is not None
    QMetaObject.invokeMethod(item, "togglePopup")
    assert _until(lambda: popup.property("visible") is True)

    _turn(item, -60)
    assert name.property("text") == "System (C:)"
    _turn(item, -60)
    assert name.property("text") == "USB drive (E:)"
    assert [(texts[1], current) for texts, current in _rows(drives)] == [
        ("System (C:)", False),
        ("USB drive (E:)", True),
    ]
    _turn(item, -120)
    assert name.property("text") == "System (C:)"
    _turn(item, 120)
    assert name.property("text") == "USB drive (E:)"

    QMetaObject.invokeMethod(item, "togglePopup")
    assert _until(lambda: popup.property("visible") is False)
    assert name.property("text") == "System (C:)"
    assert warnings == []


def _reader_runs() -> bool:
    return any(thread.name == "DiskWorker" for thread in threading.enumerate())


def test_the_reader_serves_every_widget_and_stops_with_the_last(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch):
    def read(_reader: DiskReader) -> list[Drive]:
        return [SYSTEM]

    monkeypatch.setattr(DiskReader, "read", read)
    first = DiskMonitor()
    wait(100)
    second = DiskMonitor()
    wait(10)
    assert first.property("drives") == second.property("drives") == [drive_info(SYSTEM)]

    sip.delete(first)
    wait(100)
    assert _reader_runs()
    sip.delete(second)
    wait(100)
    assert not _reader_runs()
