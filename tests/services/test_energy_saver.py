from ctypes import sizeof
from ctypes.wintypes import DWORD
from typing import Any

import pytest
from PyQt6.QtCore import QMetaObject, QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine

from core.qml_types import register_qml_types
from core.services.energy_saver import energy_saver as service
from core.services.energy_saver.energy_saver import EnergySaver
from core.utils.win32.undocumented import WNF_PO_ENERGY_SAVER_STATE, WNF_PO_ENERGY_SAVER_STATE_V2
from tests.support.qt import renew_singleton, wait


def test_qml_switches_it_and_follows_windows(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch):
    windows = False

    def is_on(_self: EnergySaver) -> bool:
        return windows

    def switch(_self: EnergySaver, on: bool) -> None:
        nonlocal windows
        windows = on

    monkeypatch.setattr(service, "READ_INTERVAL_MS", 10)
    monkeypatch.setattr(service, "APPLY_DELAY_MS", 0)
    monkeypatch.setattr(EnergySaver, "_is_on", is_on)
    monkeypatch.setattr(EnergySaver, "_switch", switch)
    register_qml_types()
    renew_singleton(EnergySaver)
    engine = QQmlEngine()
    component = QQmlComponent(engine)
    component.setData(
        b"""
        import QtQml
        import Yasb
        QtObject {
            property bool active: EnergySaver.active
            function turnOn() { EnergySaver.setActive(true) }
        }
        """,
        QUrl(),
    )
    item = component.create()
    assert item is not None, [error.toString() for error in component.errors()]
    assert item.property("active") is False

    QMetaObject.invokeMethod(item, "turnOn")
    wait(50)
    assert windows and item.property("active") is True

    # Turned off in Windows Settings
    windows = False
    wait(50)
    assert item.property("active") is False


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
    qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch, on: bool, plugged_in: bool, percent: int, published: int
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

    monkeypatch.setattr(service, "GetSystemPowerStatus", power_status)
    monkeypatch.setattr(service, "RtlPublishWnfStateData", publish)
    monkeypatch.setattr(EnergySaver, "_threshold", staticmethod(lambda: 20))
    EnergySaver().setActive(on)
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
    qapp: QGuiApplication,
    monkeypatch: pytest.MonkeyPatch,
    new_state: list[int] | None,
    old_state: list[int] | None,
    on: bool,
):
    states = {WNF_PO_ENERGY_SAVER_STATE_V2: new_state, WNF_PO_ENERGY_SAVER_STATE: old_state}

    def query(name: Any, _type: None, _scope: None, _stamp: Any, data: Any, size: Any) -> int:
        values = states[name._obj.value]
        if values is None:
            return -0x3FFFFFCC  # STATUS_OBJECT_NAME_NOT_FOUND
        data[: len(values)] = values
        size._obj.value = len(values) * sizeof(DWORD)
        return 0

    monkeypatch.setattr(service, "NtQueryWnfStateData", query)
    assert EnergySaver().property("active") is on
