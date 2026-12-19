# pyright: reportPrivateUsage=false
import _winapi
import os
import threading
from collections.abc import Callable, Iterator
from ctypes import create_string_buffer
from typing import Any

import pytest
from PyQt6.QtCore import QCoreApplication, QEvent, QMetaObject, QModelIndex, QObject, QUrl, pyqtSignal
from PyQt6.QtGui import QColor, QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine, QQmlError, QQmlProperty
from PyQt6.QtQuick import QQuickItem, QQuickWindow

from core.qml_types import register_qml_types
from core.services.logitech import hidpp
from core.services.logitech import monitor as monitor_module
from core.services.logitech.hid_io import Collection, CollectionInfo
from core.services.logitech.hidpp import Battery
from core.services.logitech.manager import Endpoint, LogitechManager
from core.services.logitech.monitor import LogitechDeviceList, LogitechMonitor
from core.utils.win32.bindings.kernel32 import CreateEvent, kernel32
from core.utils.win32.constants import FILE_FLAG_OVERLAPPED, GENERIC_READ, GENERIC_WRITE, OPEN_EXISTING
from core.widget_files import BUILTIN_WIDGETS_DIR
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait

RECEIVER = "receiver-path"


def test_unified_battery_gives_a_percentage_or_only_a_level():
    assert hidpp.parse_battery(hidpp.UNIFIED_BATTERY, bytes([72, 4, 1, 1])) == Battery(
        percent=72, level="good", charging=True, source="percent"
    )
    assert hidpp.parse_battery(hidpp.UNIFIED_BATTERY, bytes([0, 2, 0, 0])) == Battery(level="low", source="level")
    assert hidpp.parse_battery(hidpp.UNIFIED_BATTERY, bytes([100, 8, 3, 1])) == Battery(
        percent=100, level="full", full=True, source="percent"
    )
    assert hidpp.parse_battery(hidpp.UNIFIED_BATTERY, bytes([72, 4, 0, 0]), gauge=False) == Battery(
        level="good", source="level"
    )


def test_battery_status_steps_get_a_level():
    assert hidpp.parse_battery(hidpp.BATTERY_STATUS, bytes([50, 20, 0]), gauge=False) == Battery(
        percent=50, level="good", source="steps"
    )
    assert [hidpp.steps_level(value) for value in (5, 10, 11, 29, 30, 80, 81, 100)] == [
        "critical",
        "critical",
        "low",
        "low",
        "good",
        "good",
        "full",
        "full",
    ]


def test_battery_status_with_a_gauge_gives_a_percentage():
    assert hidpp.parse_battery(hidpp.BATTERY_STATUS, bytes([45, 44, 1])) == Battery(
        percent=45, level="low", charging=True, source="percent"
    )


def test_battery_status_has_no_reading_while_charging():
    assert hidpp.parse_battery(hidpp.BATTERY_STATUS, bytes([0, 0, 1]), gauge=False) == Battery(
        charging=True, source="steps"
    )
    assert hidpp.parse_battery(hidpp.BATTERY_STATUS, bytes([0, 0, 3]), gauge=False) == Battery(
        percent=100, level="full", full=True, source="steps"
    )


def test_battery_voltage_is_estimated_as_a_percentage():
    battery = hidpp.parse_battery(hidpp.BATTERY_VOLTAGE, bytes([0x0F, 0x6E, 0x00]))
    assert battery == Battery(percent=74, level="good", voltage=3950, source="voltage")
    full = hidpp.parse_battery(hidpp.BATTERY_VOLTAGE, bytes([0x10, 0x5A, 0x81]))
    assert full is not None and full.full and not full.charging
    charging = hidpp.parse_battery(hidpp.BATTERY_VOLTAGE, bytes([0x0F, 0x6E, 0x80]))
    assert charging is not None and charging.charging and not charging.full
    fault = hidpp.parse_battery(hidpp.BATTERY_VOLTAGE, bytes([0x0F, 0x6E, 0x82]))
    assert fault is not None and not fault.charging and not fault.full
    critical = hidpp.parse_battery(hidpp.BATTERY_VOLTAGE, bytes([0x0F, 0x6E, 0x20]))
    assert critical is not None and critical.level == "critical"


def test_the_capability_says_whether_a_device_measures_a_percentage():
    assert hidpp.has_gauge(hidpp.UNIFIED_BATTERY, bytes([0x0F, 0x02]))
    assert not hidpp.has_gauge(hidpp.UNIFIED_BATTERY, bytes([0x0F, 0x00]))
    assert hidpp.has_gauge(hidpp.BATTERY_STATUS, bytes([100, 0x02]))
    assert not hidpp.has_gauge(hidpp.BATTERY_STATUS, bytes([4, 0x04]))
    assert not hidpp.has_gauge(hidpp.BATTERY_STATUS, bytes([4, 0x02]))


def test_voltage_estimate_stays_within_0_and_100():
    assert hidpp.voltage_percent(4300) == 100
    assert hidpp.voltage_percent(3400) == 0
    assert hidpp.voltage_percent(3811) == 50
    assert [hidpp.voltage_percent(mv) for mv in range(3500, 4200, 50)] == sorted(
        hidpp.voltage_percent(mv) for mv in range(3500, 4200, 50)
    )


def test_a_reply_must_carry_the_requests_software_id():
    reply = hidpp.long_request(2, 7, 0, 5, 50, 20)
    assert hidpp.is_reply(reply, 2, 7, 0, 5)
    assert not hidpp.is_reply(reply, 2, 7, 0, 6)
    assert not hidpp.is_reply(reply, 1, 7, 0, 5)


def test_errors_from_the_device_and_from_the_receiver():
    device_error = bytes([0x11, 1, 0xFF, 0, 0x03, 0x05]).ljust(20, b"\0")
    assert hidpp.is_error(device_error, 1, 0, 0, 3)
    empty_slot = bytes([0x10, 3, 0x8F, 0x00, 0x1A, 0x09, 0])
    assert hidpp.is_error(empty_slot, 3, 0, 1, 0xA)
    assert not hidpp.is_error(empty_slot, 3, 0, 1, 0xB)


def test_connection_notifications_say_whether_the_link_is_up():
    assert hidpp.connection_change(bytes([0x10, 1, 0x41, 0x04, 0x22, 0x82, 0x40])) == (1, True)
    assert hidpp.connection_change(bytes([0x10, 2, 0x41, 0x04, 0x61, 0x8A, 0x40])) == (2, False)
    assert hidpp.connection_change(bytes([0x11, 1, 0x41, 0x10, 0x01]).ljust(20, b"\0")) == (1, True)
    assert hidpp.connection_change(bytes([0x10, 0xFF, 0x41, 0, 0, 0, 0])) is None


def test_notifications_have_software_id_0():
    assert hidpp.notification_feature(bytes([0x11, 1, 8, 0x00, 50]).ljust(20, b"\0")) == (1, 8, 0)
    assert hidpp.notification_feature(bytes([0x11, 1, 8, 0x05, 50]).ljust(20, b"\0")) is None


def test_collections_of_one_interface_group_together():
    short = CollectionInfo(r"\\?\HID#VID_046D&PID_C52B&MI_02&Col01#7&279f316b&0&0000#{4d1e}", 0xFF00, 7, 7)
    long = CollectionInfo(r"\\?\HID#VID_046D&PID_C52B&MI_02&Col02#7&279f316b&0&0001#{4d1e}", 0xFF00, 20, 20)
    other = CollectionInfo(r"\\?\HID#VID_046D&PID_C548&MI_02&Col02#7&1111aaaa&0&0001#{4d1e}", 0xFF00, 20, 20)
    assert short.group == long.group != other.group


class FakeDevice:
    def __init__(
        self,
        name: str,
        kind: int,
        features: dict[int, int],
        battery: bytes,
        unit: bytes = b"\0\0\0\0",
        capability: bytes = b"",
    ) -> None:
        self.name = name.encode()
        self.kind = kind
        self.features = features | {hidpp.DEVICE_INFO: 2}
        self.battery = battery
        self.unit = unit
        self.capability = capability

    def answer(self, feature_index: int, function: int, params: tuple[int, ...]) -> bytes:
        if feature_index == 0:
            feature = (params[0] << 8) | params[1]
            return bytes([self.features.get(feature, 0)])
        if feature_index == self.features[hidpp.DEVICE_INFO]:
            return bytes([1, *self.unit, 0, 6])
        if feature_index == self.features.get(hidpp.DEVICE_NAME):
            if function == 0:
                return bytes([len(self.name)])
            if function == 1:
                return self.name[params[0] : params[0] + 16]
            return bytes([self.kind])
        feature = next(feature for feature, index in self.features.items() if index == feature_index)
        if function == hidpp.capability_request_function(feature):
            return self.capability
        return self.battery


MOUSE = FakeDevice(
    "MX Master 3",
    3,
    {hidpp.DEVICE_NAME: 3, hidpp.BATTERY_STATUS: 8},
    bytes([50, 20, 0]),
    bytes([0xD0, 0xB2, 0xC0, 0xF8]),
    bytes([4, 0x04]),
)
OTHER_MOUSE = FakeDevice(
    "MX Master 3",
    3,
    {hidpp.DEVICE_NAME: 3, hidpp.BATTERY_STATUS: 8},
    bytes([90, 50, 0]),
    bytes([0x11, 0x22, 0x33, 0x44]),
    bytes([4, 0x04]),
)
KEYBOARD = FakeDevice(
    "MX Keys S",
    0,
    {hidpp.DEVICE_NAME: 3, hidpp.UNIFIED_BATTERY: 6},
    bytes([81, 4, 0, 0]),
    capability=bytes([0x0F, 0x02]),
)
NO_BATTERY = FakeDevice("Wired Keyboard", 0, {hidpp.DEVICE_NAME: 3}, b"")


class Harness:
    def __init__(self, manager: LogitechManager) -> None:
        self.manager = manager
        self.devices: dict[int, FakeDevice] = {}
        self.registers: list[tuple[int, int, tuple[int, ...]]] = []
        self.notification_flags = bytes([0, 0, 0])
        self.announce_works = True
        self.published: list[list[dict[str, Any]]] = []
        manager.devices_changed.connect(self.published.append)

    def request(self, _endpoint: Endpoint, index: int, feature_index: int, function: int, *params: int):
        device = self.devices.get(index)
        return device.answer(feature_index, function, params) if device else None

    def register(self, endpoint: Endpoint, sub_id: int, register: int, *params: int) -> bytes | None:
        self.registers.append((sub_id, register, params))
        if register == hidpp.REGISTER_NOTIFICATIONS:
            return self.notification_flags if sub_id == hidpp.GET_REGISTER else bytes(3)
        if not self.announce_works:
            return None
        for index in self.devices:
            self.manager._on_report(endpoint, bytes([0x10, index, 0x41, 0x04, 0x22, 0, 0]))
        return bytes(3)

    def run_tasks(self) -> None:
        while self.manager._tasks:
            self.manager._run_task(*self.manager._tasks.popleft())

    def rows(self) -> dict[str, dict[str, Any]]:
        return {row["name"]: row for row in self.manager.rows}


@pytest.fixture
def harness(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch) -> Iterator[Harness]:
    manager = LogitechManager()
    harness = Harness(manager)
    monkeypatch.setattr(manager, "_request", harness.request)
    monkeypatch.setattr(manager, "_register", harness.register)
    manager._endpoints[RECEIVER] = Endpoint(RECEIVER, hidpp.USAGE_PAGE_RECEIVER)
    yield harness
    manager.stop()


def start_receiver(harness: Harness) -> Endpoint:
    endpoint = harness.manager._endpoints[RECEIVER]
    harness.manager._start(endpoint)
    harness.run_tasks()
    return endpoint


def battery_notification(index: int, feature_index: int, *params: int) -> bytes:
    return bytes([0x11, index, feature_index, 0x00, *params]).ljust(20, b"\0")


def test_a_receiver_lists_its_devices_with_their_battery(harness: Harness):
    harness.devices = {1: MOUSE, 2: KEYBOARD}
    endpoint = start_receiver(harness)
    assert endpoint.connection == "receiver"
    rows = harness.rows()
    assert rows["MX Master 3"] | {"id": ""} == {
        "id": "",
        "name": "MX Master 3",
        "kind": "mouse",
        "connection": "receiver",
        "online": True,
        "percent": 50,
        "level": "good",
        "charging": False,
        "full": False,
        "voltage": -1,
        "source": "steps",
    }
    assert (rows["MX Keys S"]["kind"], rows["MX Keys S"]["percent"], rows["MX Keys S"]["source"]) == (
        "keyboard",
        81,
        "percent",
    )


def test_the_receiver_is_asked_for_connection_notifications_only_when_they_are_off(harness: Harness):
    start_receiver(harness)
    assert (hidpp.SET_REGISTER, hidpp.REGISTER_NOTIFICATIONS, (0, 1, 0)) in harness.registers

    harness.registers.clear()
    harness.notification_flags = bytes([0x10, 0x01, 0x00])
    start_receiver(harness)
    assert all(sub_id == hidpp.GET_REGISTER for sub_id, register, _ in harness.registers if register == 0)


def test_without_announcements_every_slot_is_tried(harness: Harness):
    harness.announce_works = False
    harness.devices = {4: MOUSE}
    start_receiver(harness)
    assert list(harness.rows()) == ["MX Master 3"]


def test_battery_notifications_update_the_row(harness: Harness):
    harness.devices = {1: MOUSE, 2: KEYBOARD}
    endpoint = start_receiver(harness)
    published = len(harness.published)
    harness.manager._on_report(endpoint, battery_notification(1, 8, 20, 5, 0))
    assert harness.rows()["MX Master 3"]["percent"] == 20
    assert len(harness.published) == published + 1
    harness.manager._on_report(endpoint, battery_notification(1, 5, 1, 2, 3))
    assert len(harness.published) == published + 1


def test_a_device_that_drops_off_keeps_its_last_reading(harness: Harness):
    harness.devices = {1: MOUSE}
    endpoint = start_receiver(harness)
    harness.manager._on_report(endpoint, bytes([0x10, 1, 0x41, 0x04, 0x62, 0, 0]))
    row = harness.rows()["MX Master 3"]
    assert (row["online"], row["percent"]) == (False, 50)
    MOUSE_LATER = FakeDevice("MX Master 3", 3, MOUSE.features, bytes([20, 5, 0]))
    harness.devices[1] = MOUSE_LATER
    harness.manager._on_report(endpoint, bytes([0x10, 1, 0x41, 0x04, 0x22, 0, 0]))
    harness.run_tasks()
    row = harness.rows()["MX Master 3"]
    assert (row["online"], row["percent"]) == (True, 20)


def test_a_device_asleep_at_start_is_read_when_it_wakes(harness: Harness):
    endpoint = start_receiver(harness)
    assert harness.rows() == {}
    harness.devices[2] = KEYBOARD
    harness.manager._on_report(endpoint, battery_notification(2, 6, 80, 4, 0, 0))
    harness.run_tasks()
    assert harness.rows()["MX Keys S"]["percent"] == 81


def test_devices_without_a_battery_are_left_out_and_not_asked_again(harness: Harness):
    harness.devices = {1: NO_BATTERY}
    endpoint = start_receiver(harness)
    assert harness.rows() == {}
    harness.manager._on_report(endpoint, battery_notification(1, 4, 1, 2, 3))
    assert not harness.manager._tasks


def test_refresh_reads_only_the_online_devices(harness: Harness):
    harness.devices = {1: MOUSE, 2: KEYBOARD}
    endpoint = start_receiver(harness)
    harness.manager._on_report(endpoint, bytes([0x10, 2, 0x41, 0x04, 0x61, 0, 0]))
    harness.manager.refresh()
    harness.manager._take_commands()
    assert [(task, index) for task, _, index in harness.manager._tasks] == [("battery", 1)]


def test_a_refresh_finishes_once_its_devices_have_answered(harness: Harness):
    harness.devices = {1: MOUSE, 2: KEYBOARD}
    start_receiver(harness)
    finished: list[bool] = []
    harness.manager.refresh_finished.connect(lambda: finished.append(True))
    harness.manager.refresh()
    harness.manager._take_commands()
    harness.manager._finish_refresh()
    assert finished == []
    harness.run_tasks()
    harness.manager._finish_refresh()
    assert finished == [True]
    harness.manager._devices.clear()
    harness.manager.refresh()
    harness.manager._take_commands()
    harness.manager._finish_refresh()
    assert finished == [True, True]


def test_a_removed_receiver_leaves_its_devices_offline(harness: Harness):
    harness.devices = {1: MOUSE}
    endpoint = start_receiver(harness)
    harness.manager._tasks.append(("battery", RECEIVER, 1))
    del harness.manager._endpoints[RECEIVER]
    harness.manager._set_offline(lambda device: device.endpoint == endpoint.key)
    harness.run_tasks()
    assert harness.rows()["MX Master 3"]["online"] is False


def test_a_receiver_moved_to_another_port_does_not_list_its_devices_twice(harness: Harness):
    harness.devices = {1: MOUSE}
    endpoint = start_receiver(harness)
    del harness.manager._endpoints[RECEIVER]
    harness.manager._set_offline(lambda device: device.endpoint == endpoint.key)
    moved = Endpoint("other-port", hidpp.USAGE_PAGE_RECEIVER)
    harness.manager._endpoints[moved.key] = moved
    harness.manager._start(moved)
    harness.run_tasks()
    assert [(row["name"], row["online"]) for row in harness.manager.rows] == [("MX Master 3", True)]


BLUETOOTH = "bluetooth-path"


def connect_bluetooth(harness: Harness, device: FakeDevice) -> Endpoint:
    endpoint = Endpoint(BLUETOOTH, hidpp.USAGE_PAGE_BLUETOOTH)
    harness.manager._endpoints[BLUETOOTH] = endpoint
    harness.devices[hidpp.RECEIVER_INDEX] = device
    harness.manager._start(endpoint)
    harness.run_tasks()
    return endpoint


def remove_bluetooth(harness: Harness) -> None:
    del harness.manager._endpoints[BLUETOOTH]
    harness.manager._set_offline(lambda device: device.endpoint == BLUETOOTH)


def connections(harness: Harness) -> list[tuple[str, str, bool]]:
    return [(row["name"], row["connection"], row["online"]) for row in harness.manager.rows]


def test_a_device_switched_to_the_receiver_before_bluetooth_drops_is_listed_once(harness: Harness):
    endpoint = start_receiver(harness)
    connect_bluetooth(harness, MOUSE)
    harness.devices[1] = MOUSE
    harness.manager._on_report(endpoint, bytes([0x10, 1, 0x41, 0x04, 0x22, 0, 0]))
    harness.run_tasks()
    remove_bluetooth(harness)
    assert connections(harness) == [("MX Master 3", "receiver", True)]


def test_identical_devices_are_told_apart_by_their_unit_id(harness: Harness):
    harness.devices = {1: MOUSE, 2: OTHER_MOUSE}
    endpoint = start_receiver(harness)
    harness.manager._on_report(endpoint, bytes([0x10, 2, 0x41, 0x04, 0x62, 0, 0]))
    harness.manager._on_report(endpoint, bytes([0x10, 1, 0x41, 0x04, 0x22, 0, 0]))
    harness.run_tasks()
    rows = sorted((row["percent"], row["online"]) for row in harness.manager.rows)
    assert rows == [(50, True), (90, False)]


def test_closing_after_a_read_windows_refused_does_not_wait():
    name = rf"\\.\pipe\yasb-logitech-test-{os.getpid()}"
    server = _winapi.CreateNamedPipe(name, _winapi.PIPE_ACCESS_DUPLEX, 0, 1, 64, 64, 0, 0)
    client = kernel32.CreateFileW(
        name, GENERIC_READ | GENERIC_WRITE, 0, None, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, None
    )
    collection = Collection(
        CollectionInfo(name, hidpp.USAGE_PAGE_RECEIVER, 20, 20),
        client,
        CreateEvent(None, True, False, None),
        CreateEvent(None, True, False, None),
        create_string_buffer(20),
    )
    _winapi.CloseHandle(server)
    assert not collection.start_read()
    closing = threading.Thread(target=collection.close, daemon=True)
    closing.start()
    closing.join(2)
    assert not closing.is_alive()


def test_a_manager_that_never_started_stops(qapp: QGuiApplication):
    LogitechManager().stop()


class FakeManager(QObject):
    devices_changed = pyqtSignal(object)
    refresh_finished = pyqtSignal()

    def __init__(self) -> None:
        super().__init__()
        self.rows: list[dict[str, Any]] = []
        self.refreshed = 0
        self.released = 0

    def refresh(self) -> None:
        self.refreshed += 1

    def release(self) -> None:
        self.released += 1


def row(name: str, percent: int, online: bool = True) -> dict[str, Any]:
    return {"id": name, "name": name, "percent": percent, "online": online}


def test_the_monitor_follows_the_manager(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch):
    manager = FakeManager()
    manager.rows = [row("mouse", 50)]
    monkeypatch.setattr(monitor_module.LogitechManager, "acquire", lambda: manager)
    monitor = LogitechMonitor()
    devices = monitor.devices
    assert isinstance(devices, LogitechDeviceList)
    assert devices.rows == [row("mouse", 50)]

    manager.devices_changed.emit([row("mouse", 20), row("keys", 80)])
    assert devices.rows == [row("mouse", 20), row("keys", 80)]
    assert devices.count == 2

    monitor.refresh()
    assert manager.refreshed == 1


def test_the_monitor_loads_from_refresh_until_the_manager_finishes(
    qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch
):
    manager = FakeManager()
    monkeypatch.setattr(monitor_module.LogitechManager, "acquire", lambda: manager)
    monkeypatch.setattr(monitor_module, "MIN_LOADING_MS", 50)
    monitor = LogitechMonitor()
    other = LogitechMonitor()
    assert monitor.loading is False

    monitor.refresh()
    monitor.refresh()
    assert monitor.loading is True and manager.refreshed == 1
    manager.refresh_finished.emit()
    assert monitor.loading is True
    until(lambda: monitor.loading is False)
    assert other.loading is False


def test_a_battery_change_updates_the_row_in_place(qapp: QGuiApplication):
    devices = LogitechDeviceList()
    devices.update([row("mouse", 50), row("keys", 80)])
    changed: list[int] = []
    inserted: list[int] = []

    def on_changed(top: QModelIndex, _bottom: QModelIndex) -> None:
        changed.append(top.row())

    def on_inserted(_parent: QModelIndex, first: int, _last: int) -> None:
        inserted.append(first)

    devices.dataChanged.connect(on_changed)
    devices.rowsInserted.connect(on_inserted)
    devices.update([row("mouse", 20), row("keys", 80)])
    assert changed == [0]
    assert inserted == []


def device(name: str, kind: str, percent: int, **fields: Any) -> dict[str, Any]:
    row = {
        "id": name,
        "name": name,
        "kind": kind,
        "connection": "receiver",
        "online": True,
        "percent": percent,
        "level": "",
        "charging": False,
        "full": False,
        "voltage": -1,
        "source": "steps",
    }
    return row | fields


MOUSE_ROW = device("Wireless Mouse MX Master 3", "mouse", 50)
KEYS_ROW = device("MX Keys Wireless Keyboard", "keyboard", 8, source="percent")


@pytest.fixture
def fake_manager(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch) -> FakeManager:
    manager = FakeManager()
    monkeypatch.setattr(monitor_module.LogitechManager, "acquire", lambda: manager)
    return manager


@pytest.fixture
def widget(fake_manager: FakeManager) -> Iterator[tuple[QQuickItem, list[str]]]:
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []

    def collect_warnings(errors: list[QQmlError]) -> None:
        warnings.extend(error.toString() for error in errors)

    engine.warnings.connect(collect_warnings)
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(BUILTIN_WIDGETS_DIR / "Logitech" / "Logitech.qml")))
    item = create_with_bar(component)
    assert isinstance(item, QQuickItem), [error.toString() for error in component.errors()]
    host = QQuickWindow()
    host.resize(300, 36)
    item.setParentItem(host.contentItem())
    host.show()
    try:
        yield item, warnings
    finally:
        item.setParentItem(None)
        item.deleteLater()
        QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete.value)
        host.close()
        engine.deleteLater()
        QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete.value)


def until(condition: Callable[[], Any]) -> None:
    for _ in range(200):
        if condition():
            return
        wait(10)
    assert condition()


def bar_devices(item: QQuickItem) -> list[tuple[str, str]]:
    shown: list[tuple[str, str]] = []

    def collect(parent: QQuickItem) -> None:
        for child in parent.childItems():
            if child.objectName() == "device":
                if child.isVisible():
                    icon, label = find_item(child, "icon"), find_item(child, "label")
                    assert icon is not None and label is not None
                    shown.append((icon.property("text"), label.property("text")))
                continue
            collect(child)

    collect(item)
    return shown


def test_the_bar_shows_each_device_with_its_battery(fake_manager: FakeManager, widget: tuple[QQuickItem, list[str]]):
    item, warnings = widget
    assert item.property("visible") is False
    fake_manager.devices_changed.emit([MOUSE_ROW, KEYS_ROW])
    assert bar_devices(item) == [("\ue962", "50%"), ("\ue765", "8%")]
    assert item.property("visible") is True

    settings = item.property("settings")
    settings.setProperty("label", "{name}: {percent}%")
    settings.setProperty("deviceAliases", {"MX Keys Wireless Keyboard": "Keys"})
    assert bar_devices(item) == [("\ue962", "Wireless Mouse MX Master 3: 50%"), ("\ue765", "Keys: 8%")]
    assert not warnings


def test_a_low_battery_colours_the_device(fake_manager: FakeManager, widget: tuple[QQuickItem, list[str]]):
    item, warnings = widget
    settings = item.property("settings")
    settings.setProperty("criticalColor", QColor("#ff0000"))
    settings.setProperty("textColor", QColor("#ffffff"))
    fake_manager.devices_changed.emit([KEYS_ROW])

    def colours() -> tuple[str, str]:
        devices = [child for child in item.childItems()[0].childItems() if child.objectName() == "device"]
        icon, label = find_item(devices[0], "icon"), find_item(devices[0], "label")
        assert icon is not None and label is not None
        return icon.property("color").name(), label.property("color").name()

    assert colours() == ("#ff0000", "#ff0000")
    fake_manager.devices_changed.emit([KEYS_ROW | {"percent": 80}])
    until(lambda: colours() == ("#ffffff", "#ffffff"))
    settings.setProperty("chargingColor", QColor("#00ff00"))
    fake_manager.devices_changed.emit([KEYS_ROW | {"percent": 80, "charging": True}])
    until(lambda: colours() == ("#00ff00", "#ffffff"))
    assert not warnings


def test_a_device_with_only_a_level_shows_the_level(fake_manager: FakeManager, widget: tuple[QQuickItem, list[str]]):
    item, warnings = widget
    fake_manager.devices_changed.emit([device("Pebble", "", -1, level="low", source="level")])
    assert bar_devices(item) == [("\ue772", "low")]
    assert not warnings


def test_a_device_that_cannot_measure_while_charging_shows_only_its_icons(
    fake_manager: FakeManager, widget: tuple[QQuickItem, list[str]]
):
    item, warnings = widget
    fake_manager.devices_changed.emit([KEYS_ROW | {"percent": -1, "charging": True}])
    assert bar_devices(item) == [("\ue765", "")]
    item.setProperty("showAlternate", True)
    assert bar_devices(item) == [("\ue765", "MX Keys Wireless Keyboard")]
    tooltip = item.findChild(QObject, "tooltip")
    assert tooltip is not None
    assert tooltip.property("text") == "MX Keys Wireless Keyboard: charging"
    assert not warnings


def test_a_device_without_an_icon_says_charging(fake_manager: FakeManager, widget: tuple[QQuickItem, list[str]]):
    item, warnings = widget
    settings = item.property("settings")
    settings.setProperty("deviceIcons", {})
    settings.setProperty("genericIcon", "")
    fake_manager.devices_changed.emit([KEYS_ROW | {"percent": -1, "charging": True}])
    assert bar_devices(item) == [("", "charging")]
    icon = find_item(item, "icon")
    assert icon is not None and not icon.isVisible()
    assert not warnings


def test_a_charging_device_blinks_its_icon(fake_manager: FakeManager, widget: tuple[QQuickItem, list[str]]):
    item, warnings = widget
    settings = item.property("settings")
    settings.setProperty("blinkInterval", 20)
    settings.setProperty("chargingColor", QColor("#00ff00"))
    settings.setProperty("textColor", QColor("#ffffff"))
    fake_manager.devices_changed.emit([KEYS_ROW | {"percent": 80, "charging": True}])
    icon = find_item(item, "icon")
    assert icon is not None
    seen: set[str] = set()
    until(lambda: seen.add(icon.property("color").name()) or {"#00ff00", "#ffffff"} <= seen)

    fake_manager.devices_changed.emit([KEYS_ROW | {"percent": 80}])
    until(lambda: icon.property("color").name() == "#ffffff")
    wait(100)
    assert icon.property("color").name() == "#ffffff"
    assert not warnings


def test_offline_devices_stay_and_hidden_ones_leave_the_bar(
    fake_manager: FakeManager, widget: tuple[QQuickItem, list[str]]
):
    item, warnings = widget
    fake_manager.devices_changed.emit([MOUSE_ROW, KEYS_ROW | {"online": False}])
    assert [label for _, label in bar_devices(item)] == ["50%", "8%"]

    settings = item.property("settings")
    settings.setProperty("showOffline", False)
    assert [label for _, label in bar_devices(item)] == ["50%"]
    settings.setProperty("showOffline", True)

    settings.setProperty("hiddenDevices", ["Wireless Mouse MX Master 3", "MX Keys Wireless Keyboard"])
    assert bar_devices(item) == []
    assert item.property("visible") is False
    settings.setProperty("hideEmpty", False)
    assert item.property("visible") is True
    assert not warnings


def test_the_icon_alone_takes_the_lowest_battery_colour(
    fake_manager: FakeManager, widget: tuple[QQuickItem, list[str]]
):
    item, warnings = widget
    settings = item.property("settings")
    settings.setProperty("icon", "\ue7f7")
    settings.setProperty("showDevices", False)
    settings.setProperty("criticalColor", QColor("#ff0000"))
    settings.setProperty("chargingColor", QColor("#00ff00"))
    settings.setProperty("textColor", QColor("#ffffff"))
    settings.setProperty("blinkInterval", 20)
    assert item.property("visible") is True
    icon = find_item(item, "barIcon")
    assert icon is not None and icon.isVisible()
    assert icon.property("text") == "\ue7f7"

    fake_manager.devices_changed.emit([MOUSE_ROW, KEYS_ROW])
    assert bar_devices(item) == []
    until(lambda: icon.property("color").name() == "#ff0000")
    fake_manager.devices_changed.emit([MOUSE_ROW, KEYS_ROW | {"online": False}])
    until(lambda: icon.property("color").name() == "#ffffff")
    fake_manager.devices_changed.emit([MOUSE_ROW | {"charging": True}, KEYS_ROW | {"online": False}])
    seen: set[str] = set()
    until(lambda: seen.add(icon.property("color").name()) or {"#00ff00", "#ffffff"} <= seen)

    settings.setProperty("showDevices", True)
    assert [label for _, label in bar_devices(item)] == ["50%", "8%"]
    assert not warnings


def test_the_tooltip_lists_every_device(fake_manager: FakeManager, widget: tuple[QQuickItem, list[str]]):
    item, warnings = widget
    tooltip = item.findChild(QObject, "tooltip")
    assert tooltip is not None
    assert tooltip.property("text") == "No Logitech devices"
    fake_manager.devices_changed.emit([MOUSE_ROW | {"charging": True}, KEYS_ROW | {"online": False}])
    assert tooltip.property("text") == (
        "Wireless Mouse MX Master 3: 50% (charging)\nMX Keys Wireless Keyboard: 8% (offline)"
    )
    assert not warnings


def test_the_popup_lists_the_devices_and_reads_them_again(
    fake_manager: FakeManager, widget: tuple[QQuickItem, list[str]]
):
    item, warnings = widget
    fake_manager.devices_changed.emit([MOUSE_ROW, KEYS_ROW | {"charging": True, "connection": "bluetooth"}])
    QMetaObject.invokeMethod(item, "togglePopup")
    popup = item.findChild(QObject, "popup")
    assert popup is not None
    window = QQmlProperty.read(popup, "window")
    until(lambda: window.isVisible())
    content = window.contentItem()
    rows = find_item(content, "popupDevices")
    assert rows is not None and rows.property("count") == 2

    statuses: list[str] = []

    def collect(parent: QQuickItem) -> None:
        for child in parent.childItems():
            if child.objectName() == "status":
                statuses.append(child.property("text"))
            collect(child)

    collect(content)
    assert statuses == ["Receiver", "Bluetooth \u00b7 charging"]

    refresh, loading = find_item(content, "refresh"), find_item(content, "loading")
    assert refresh is not None and loading is not None
    monitor = item.findChild(LogitechMonitor)
    assert monitor is not None
    assert loading.property("running") is False
    monitor.refresh()
    assert fake_manager.refreshed == 1
    assert loading.property("running") is True and refresh.property("enabled") is False
    fake_manager.refresh_finished.emit()
    until(lambda: loading.property("running") is False)
    assert refresh.property("enabled") is True
    assert not warnings
