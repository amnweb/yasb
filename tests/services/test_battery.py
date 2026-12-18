from ctypes import sizeof
from ctypes.wintypes import DWORD
from typing import Any

import pytest
from PyQt6.QtCore import QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem

from core.qml_types import register_qml_types
from core.services.battery import battery_api as api_module
from core.services.battery import monitor as monitor_module
from core.services.battery.battery_api import POWER_TIME_UNLIMITED, BatteryAPI, BatteryData
from core.services.battery.monitor import BatteryMonitor
from core.utils.win32.undocumented import WNF_PO_ENERGY_SAVER_STATE, WNF_PO_ENERGY_SAVER_STATE_V2
from core.widget_files import BUILTIN_WIDGETS_DIR
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait

ON_BATTERY = BatteryData(
    percent=60,
    is_charging=False,
    power_plugged=False,
    time_remaining=9000,
    rate=-12.345,
    voltage=12.4567,
    capacity=30000,
    full_capacity=50000,
    designed_capacity=60000,
    temperature=None,
    cycle_count=120,
    chemistry="LiP",
    health_percent=83.3,
)
CHARGING = BatteryData(8, True, True, POWER_TIME_UNLIMITED, None, None, None, None, None, None, None, None, None)


class FakeApi:
    def __init__(self) -> None:
        self.status: BatteryData | None = ON_BATTERY
        self.energy_saver = False

    def get_status(self) -> BatteryData | None:
        return self.status

    def is_energy_saver_on(self) -> bool:
        return self.energy_saver

    def set_energy_saver(self, on: bool) -> None:
        self.energy_saver = on


@pytest.fixture
def api(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch) -> FakeApi:
    api = FakeApi()
    monkeypatch.setattr(monitor_module.BatteryAPI, "instance", lambda: api)
    return api


def create_widget() -> tuple[QQmlEngine, QQuickItem, QQuickItem]:
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(BUILTIN_WIDGETS_DIR / "Battery" / "Battery.qml")))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [error.toString() for error in component.errors()]
    wait(10)
    # Qt only counts an item visible inside a visible parent
    root = QQuickItem()
    widget.setParentItem(root)
    return engine, root, widget


def item(widget: QQuickItem, name: str) -> QQuickItem:
    found = find_item(widget, name)
    assert found is not None, name
    return found


def test_the_monitor_publishes_the_battery_status(api: FakeApi):
    monitor = BatteryMonitor()
    wait(10)
    assert monitor.property("available") is True
    data = monitor.property("data")
    assert (data["percent"], data["charging"], data["timeText"], data["timeNatural"]) == (
        60,
        False,
        "2:30:00",
        "2 hours",
    )
    assert data["temperature"] is None

    api.status = None
    monitor.refresh()
    assert monitor.property("available") is False


def test_the_monitor_switches_energy_saver_without_a_battery(api: FakeApi, monkeypatch: pytest.MonkeyPatch):
    monkeypatch.setattr(monitor_module, "ENERGY_SAVER_DELAY_MS", 0)
    api.status = None
    monitor = BatteryMonitor()
    wait(10)
    assert monitor.property("energySaver") is False

    monitor.setEnergySaver(True)
    wait(10)
    assert monitor.property("energySaver") is True


@pytest.mark.parametrize(
    ("on", "plugged_in", "percent", "published"),
    [
        (True, False, 60, 1),
        (True, True, 60, 1),
        # Back to automatic, so Windows still turns it on at 20%
        (False, False, 60, 2),
        (False, True, 10, 2),
        # Windows would keep it on at this charge
        (False, False, 20, 0),
        (True, False, 10, 2),
        # No battery reads as 255%
        (False, True, 255, 2),
    ],
)
def test_energy_saver_overrides_windows_only_when_needed(
    monkeypatch: pytest.MonkeyPatch, on: bool, plugged_in: bool, percent: int, published: int
):
    writes: list[int] = []

    def power_status(reference: Any) -> bool:
        status = reference._obj
        status.ACLineStatus = int(plugged_in)
        status.BatteryLifePercent = percent
        return True

    def publish(_state: int, _type: None, buffer: Any, length: int, _scope: None) -> int:
        assert length == sizeof(DWORD)
        writes.append(buffer._obj.value)
        return 0

    monkeypatch.setattr(api_module, "GetSystemPowerStatus", power_status)
    monkeypatch.setattr(api_module, "RtlPublishWnfStateData", publish)
    monkeypatch.setattr(BatteryAPI, "_energy_saver_threshold", staticmethod(lambda: 20))
    BatteryAPI().set_energy_saver(on)
    assert writes == [published]


@pytest.mark.parametrize(
    ("new_state", "old_state", "on"),
    [
        # Windows 11 24H2, which can leave the old state at off
        ([0], [1, 0xFFFFFFFF], False),
        ([0x80], [1, 0xFFFFFFFF], True),
        ([0xF0], [3, 0xFFFFFFFF], True),
        # Older Windows, without the new state or with one never set
        (None, [1, 0xFFFFFFFF], False),
        (None, [3, 0xFFFFFFFF], True),
        ([], [3, 0xFFFFFFFF], True),
        (None, None, False),
    ],
)
def test_energy_saver_is_read_on_old_and_new_windows(
    monkeypatch: pytest.MonkeyPatch, new_state: list[int] | None, old_state: list[int] | None, on: bool
):
    states = {WNF_PO_ENERGY_SAVER_STATE_V2: new_state, WNF_PO_ENERGY_SAVER_STATE: old_state}

    def query(name: Any, _type: None, _scope: None, _stamp: Any, data: Any, size: Any) -> int:
        values = states[name._obj.value]
        if values is None:
            return -0x3FFFFFCC  # STATUS_OBJECT_NAME_NOT_FOUND
        data[: len(values)] = values
        size._obj.value = len(values) * sizeof(DWORD)
        return 0

    monkeypatch.setattr(api_module, "NtQueryWnfStateData", query)
    assert BatteryAPI().is_energy_saver_on() is on


def test_the_widget_fills_the_label_placeholders(api: FakeApi):
    _engine, _root, widget = create_widget()
    settings = widget.property("settings")
    settings.setProperty("label", "{percent}% {power}W {voltage}V {temperature} {health}% {chemistry} {nope}")
    label = find_item(widget, "label")
    assert label is not None
    assert label.property("text") == "60% 12.3W 12.46V N/A 83.3% LiP {nope}"
    assert widget.property("level") == "medium"
    assert item(widget, "icon").property("text") == ""

    widget.setProperty("showAlternate", True)
    assert label.property("text") == "60% | remaining: 2:30:00"
    settings.setProperty("timeRemainingNatural", True)
    assert label.property("text") == "60% | remaining: 2 hours"


def test_the_widget_shows_charging(api: FakeApi):
    api.status = CHARGING
    _engine, _root, widget = create_widget()
    widget.setProperty("showAlternate", True)
    assert widget.property("status") == "charging"
    assert widget.property("level") == "critical"
    assert item(widget, "icon").property("text") == ""
    assert item(widget, "label").property("text") == "8% | remaining: unlimited"


def test_the_widget_hides_without_a_battery(api: FakeApi):
    api.status = None
    _engine, _root, widget = create_widget()
    assert widget.property("visible") is False and widget.property("implicitWidth") == 0

    widget.property("settings").setProperty("hideUnsupported", False)
    assert widget.property("visible") is True
    assert item(widget, "label").property("text") == "Battery info not available"
