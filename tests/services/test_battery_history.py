# pyright: reportPrivateUsage=false

import ctypes
import threading
from collections.abc import Callable
from datetime import UTC, datetime
from typing import Any

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QObject, QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine

from core.qml_types import register_qml_types
from core.services.battery import history
from core.utils.win32.structs import SRU_STATS_FIELD, SRU_STATS_RECORD, SRU_STATS_RECORD_SET
from tests.support.qt import wait

NOON = datetime(2026, 12, 18, 12, tzinfo=UTC)
MINUTE = 60 * 10_000_000


class FakeSrum:
    """Answers like srumapi.dll, with each record's energy taken from energies: (state, values)."""

    def __init__(self, records: list[SRU_STATS_RECORD], energies: list[tuple[int, list[int]]] | None = None) -> None:
        self.records = (SRU_STATS_RECORD * len(records))(*records)
        self.set = SRU_STATS_RECORD_SET(len(records), self.records)
        self.energies = iter(energies or [])
        self.result = 0
        self.freed = 0
        self.values: Any = None

    def SruQueryStats(self, _provider: int, _start: Any, _end: Any, _flags: int, found: Any) -> int:
        if not self.result and len(self.records):
            found._obj.contents = self.set
        return self.result

    def SruFreeRecordSet(self, _found: Any) -> None:
        self.freed += 1

    def SruRetrieveEnergyRecord(self, _record: Any, state: Any, _components: Any, count: Any, energies: Any) -> int:
        flags, values = next(self.energies)
        self.values = (ctypes.c_ulonglong * len(values))(*values)
        state._obj.value, count._obj.value = flags, len(values)
        energies._obj.contents = ctypes.c_ulonglong.from_buffer(self.values)
        return 0


def use(monkeypatch: pytest.MonkeyPatch, library: FakeSrum) -> FakeSrum:
    for name in ("SruQueryStats", "SruFreeRecordSet", "SruRetrieveEnergyRecord"):
        monkeypatch.setattr(history, name, getattr(library, name))
    return library


def charge(minute: int, state: int, capacity: int) -> SRU_STATS_RECORD:
    time = int(NOON.timestamp()) * 10_000_000 + history.UNIX_EPOCH + minute * MINUTE
    # Type 0 fields leave the upper half of the value as it was
    garbage = 0xABCD << 32
    values = [(0, 1, time), (1, 0, garbage | state), (3, 0, garbage | 50000), (4, 0, garbage | capacity)]
    fields = (SRU_STATS_FIELD * 4)(*(SRU_STATS_FIELD(*value, None) for value in values))
    return SRU_STATS_RECORD(FieldCount=4, Fields=fields)


def test_levels_tell_the_charge_and_what_the_pc_did(monkeypatch: pytest.MonkeyPatch):
    readings = [
        (0, 0x101, 50000),  # plugged in
        (10, 0x201, 49000),  # unplugged
        (20, 0x402, 45000),  # standby on battery
        (30, 0x204, 44000),  # back, then off for more than an hour without a word
        (95, 0x202, 40000),  # goes to sleep
        (99, 0x200, 40000),  # wakes up, and restarts
        (101, 0x200, 60000),  # more than full
    ]
    library = use(monkeypatch, FakeSrum([charge(*reading) for reading in reversed(readings)]))
    levels = history.read_levels(24)
    assert [(level["percent"], level["pluggedIn"], level["state"]) for level in levels] == [
        (100, True, "active"),
        (98, False, "active"),
        (90, False, "standby"),
        (88, False, "off"),
        (80, False, "off"),
        (80, False, "off"),
        (100, False, "active"),
    ]
    assert levels[1]["stamp"] - NOON.timestamp() * 1000 == 10 * 60 * 1000
    assert library.freed == 1


@pytest.mark.parametrize(
    ("include_plugged_in", "expected"),
    [
        (False, [("Store app", 50.0), ("Tool", 40.0), ("gone.exe", 10.0)]),
        (True, [("Tool", 70.0), ("Store app", 25.0), ("gone.exe", 5.0)]),
    ],
)
def test_apps_share_the_energy_used(
    monkeypatch: pytest.MonkeyPatch, include_plugged_in: bool, expected: list[tuple[str, float]]
):
    exe = r"\Device\HarddiskVolume3\Apps\tool [x]\tool.exe"
    ids_and_energies = [
        (exe, 1, [100, 200]),
        (exe + " [Group] [Service]", 3, [100]),
        (exe, 2, [1000]),  # plugged in
        ("Vendor.Store_1.0.0.0_x64__abc", 1, [250]),
        ("Vendor.Store_2.0.0.0_x64__abc", 1, [250]),
        (r"\Device\HarddiskVolume9\gone.exe", 1, [100]),
        ("tiny", 1, [0]),
    ]
    use(
        monkeypatch,
        FakeSrum(
            [SRU_STATS_RECORD(AppId=app_id) for app_id, _, _ in ids_and_energies],
            [(state, values) for _, state, values in ids_and_energies],
        ),
    )

    def device(drive: str) -> str | None:
        return r"\Device\HarddiskVolume3" if drive == "C:" else None

    def version_strings(path: str, _names: tuple[str, ...]) -> dict[str, str]:
        assert path == r"C:\Apps\tool [x]\tool.exe"
        return {"FileDescription": "Tool"}

    def package_app(family: str) -> tuple[str, str]:
        assert family == "Vendor.Store_abc"
        return "Store app", f"{family}!App"

    monkeypatch.setattr(history, "QueryDosDevice", device)
    monkeypatch.setattr(history, "get_version_strings", version_strings)
    monkeypatch.setattr(history, "get_package_app", package_app)
    monkeypatch.setattr(history.os, "listdrives", lambda: ["C:\\", "D:\\"])

    apps = history.read_apps(24, include_plugged_in)
    assert [(app["name"], app["percent"]) for app in apps] == expected
    icons = {app["name"]: app["icon"].split("/")[3] if app["icon"] else "" for app in apps}
    assert icons == {"Store app": "app", "Tool": "file", "gone.exe": ""}


def test_nothing_recorded_is_empty_and_a_failure_is_raised(monkeypatch: pytest.MonkeyPatch):
    library = use(monkeypatch, FakeSrum([]))
    assert history.read_levels(24) == [] and history.read_apps(24, False) == []
    library.result = 5
    with pytest.raises(PermissionError):
        history.read_levels(24)


@pytest.fixture(autouse=True)
def empty_cache(monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(history.BatteryHistory, "_cached_levels", {})
    monkeypatch.setattr(history.BatteryHistory, "_cached_apps", {})


def until(ready: Callable[[], bool]) -> None:
    for _ in range(200):
        if ready():
            return
        wait(5)
    assert ready()


def test_qml_gets_the_history_without_waiting_for_it(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch):
    gui_thread = threading.get_ident()
    asked: list[int] = []
    slow = threading.Event()

    def read_levels(hours: int) -> list[dict[str, Any]]:
        assert threading.get_ident() != gui_thread
        asked.append(hours)
        return [{"percent": hours}]

    def read_apps(hours: int, include_plugged_in: bool) -> list[dict[str, Any]]:
        if hours == 48:
            slow.wait(5)
        if hours == 168:
            raise OSError
        return [{"name": f"{hours} plugged in" if include_plugged_in else str(hours)}]

    monkeypatch.setattr(history, "read_levels", read_levels)
    monkeypatch.setattr(history, "read_apps", read_apps)
    register_qml_types()
    engine = QQmlEngine()
    component = QQmlComponent(engine)
    component.setData(b"import Yasb\nBatteryHistory { hours: 48 }", QUrl())
    item = component.create()
    assert isinstance(item, QObject), [error.toString() for error in component.errors()]

    # The levels don't wait for the apps
    until(lambda: item.property("levels") == [{"percent": 48}])
    assert asked == [48]
    assert item.property("loading") is True and item.property("apps") == []

    # The late answer for 48 hours doesn't replace the one for 24
    item.setProperty("hours", 24)
    until(lambda: not item.property("loading"))
    slow.set()
    wait(50)
    assert item.property("apps") == [{"name": "24"}] and item.property("error") == ""

    item.setProperty("includePluggedIn", True)
    until(lambda: item.property("apps") == [{"name": "24 plugged in"}])

    item.setProperty("hours", 1000)
    assert item.property("hours") == 168
    wait(1)
    until(lambda: not item.property("loading"))
    assert item.property("error") == "Could not read the battery history."
    assert item.property("levels") == [{"percent": 168}]
    assert item.property("apps") == [{"name": "24 plugged in"}]


def test_a_reopened_popup_shows_the_last_history_until_the_new_one_arrives(
    qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch
):
    answers = {"levels": 1, "apps": 1}
    go_on = threading.Event()

    def read_levels(hours: int) -> list[dict[str, Any]]:
        value = answers["levels"]
        go_on.wait(5)
        return [{"percent": value, "hours": hours}]

    def read_apps(hours: int, include_plugged_in: bool) -> list[dict[str, Any]]:
        value = answers["apps"]
        go_on.wait(5)
        return [{"percent": value, "all": include_plugged_in}]

    monkeypatch.setattr(history, "read_levels", read_levels)
    monkeypatch.setattr(history, "read_apps", read_apps)

    # Closed before its answers arrive, which are kept all the same
    first = history.BatteryHistory()
    wait(10)
    assert first.property("loading") is True and first.property("levels") == []
    sip.delete(first)
    go_on.set()
    until(lambda: bool(history.BatteryHistory._cached_levels and history.BatteryHistory._cached_apps))

    go_on.clear()
    answers.update(levels=2, apps=2)
    second = history.BatteryHistory()
    wait(10)
    assert second.property("loading") is True
    assert second.property("levels") == [{"percent": 1, "hours": 24}]
    assert second.property("apps") == [{"percent": 1, "all": False}]

    # Another question has no answer yet, so the last one stays
    second.setProperty("includePluggedIn", True)
    wait(10)
    assert second.property("apps") == [{"percent": 1, "all": False}]

    go_on.set()
    until(lambda: not second.property("loading"))
    assert second.property("levels") == [{"percent": 2, "hours": 24}]
    assert second.property("apps") == [{"percent": 2, "all": True}]
    sip.delete(second)
