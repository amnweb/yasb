# pyright: reportPrivateUsage=false

from functools import cache
from pathlib import Path
from typing import Any
from unittest.mock import MagicMock

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QObject, QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem

from core.qml_types import register_qml_types
from core.services.community import system_utils
from core.services.community.system_utils import (
    CaffeineService,
    LockKeysService,
    PrivacyService,
    UsbEjectService,
)
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item

WIDGETS_DIR = Path(__file__).resolve().parents[2] / "src" / "core" / "qml" / "Yasb" / "Widgets"


@cache
def _register_qml() -> None:
    register_qml_types()


def _load_widget(name: str) -> tuple[QQuickItem, list[str]]:
    _register_qml()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []
    engine.warnings.connect(lambda errs: warnings.extend(e.toString() for e in errs))

    qml_file = WIDGETS_DIR / name / f"{name}.qml"
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(qml_file)))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [e.toString() for e in component.errors()]
    return widget, warnings


@pytest.mark.parametrize(
    ("widget_name", "item_name"),
    [
        ("LockKeys", "capsLabel"),
        ("Caffeine", "icon"),
        ("PrivacyIndicator", "cameraIcon"),
        ("UsbEject", "icon"),
        ("DiskHealth", "label"),
    ],
)
def test_widget_qml_loads_without_warnings(qapp: QGuiApplication, widget_name: str, item_name: str) -> None:
    widget, warnings = _load_widget(widget_name)
    assert not warnings, f"{widget_name} QML warnings: {warnings}"
    assert find_item(widget, item_name) is not None
    assert widget.findChild(QObject, "popup") is not None
    sip.delete(widget)


def test_lock_keys_service_refresh_toggle_and_active(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch) -> None:
    states = iter([(False, True, False), (True, True, False), (True, False, True)])
    monkeypatch.setattr(system_utils, "read_lock_states", lambda: next(states))
    fake_keybd = MagicMock()
    monkeypatch.setattr(system_utils, "keybd_event", fake_keybd)

    svc = LockKeysService()
    assert not svc.capsLock
    assert svc.numLock
    assert not svc.scrollLock

    changed: list[bool] = []
    svc.stateChanged.connect(lambda: changed.append(True))

    svc.refresh()
    assert svc.capsLock
    assert len(changed) == 1

    svc.active = False
    assert not svc.active
    assert not svc._timer.isActive()

    svc.intervalMs = 50
    assert svc.intervalMs == 100
    svc.intervalMs = 99999
    assert svc.intervalMs == 5000

    svc.toggleKey("caps")
    assert fake_keybd.call_count == 2
    svc.toggleKey("unknown")
    assert fake_keybd.call_count == 2

    svc.active = True
    assert svc.numLock is False
    assert svc.scrollLock is True
    assert svc._timer.isActive()
    sip.delete(svc)


def test_caffeine_service_awake_timer_and_restore(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch) -> None:
    fake_exec = MagicMock()
    monkeypatch.setattr(system_utils, "SetThreadExecutionState", fake_exec)

    svc = CaffeineService()
    assert not svc.awake
    assert svc.remainingSeconds == 0

    svc.keepDisplayOn = True
    svc.autoDisableMinutes = 2
    svc.setAwake(True)
    assert svc.awake
    assert svc.remainingSeconds == 120
    expected_flags = system_utils._ES_CONTINUOUS | system_utils._ES_SYSTEM_REQUIRED | system_utils._ES_DISPLAY_REQUIRED
    fake_exec.assert_called_with(expected_flags)

    svc.keepDisplayOn = False
    fake_exec.assert_called_with(system_utils._ES_CONTINUOUS | system_utils._ES_SYSTEM_REQUIRED)

    svc._tick()
    assert svc.remainingSeconds == 119

    svc._remaining_seconds = 1
    svc._tick()
    assert not svc.awake
    assert svc.remainingSeconds == 0
    fake_exec.assert_called_with(system_utils._ES_CONTINUOUS)

    svc.toggle()
    assert svc.awake
    sip.delete(svc)
    fake_exec.assert_called_with(system_utils._ES_CONTINUOUS)


def test_privacy_service_scans_consent_apps(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch) -> None:
    fake_data: dict[str, list[str]] = {
        "webcam": ["Zoom.exe"],
        "microphone": ["Discord.exe"],
    }
    monkeypatch.setattr(system_utils, "_scan_consent_apps", lambda cap: fake_data.get(cap, []))
    monkeypatch.setattr(
        system_utils,
        "run_in_worker",
        lambda fn, cb, _msg: cb(fn(), ""),
    )

    svc = PrivacyService()
    svc.active = False
    svc.intervalMs = 500
    assert svc.intervalMs == 1000
    svc.intervalMs = 60000
    assert svc.intervalMs == 30000

    svc.refresh()
    assert svc.cameraActive
    assert svc.micActive
    assert svc.cameraApps == ["Zoom.exe"]
    assert svc.micApps == ["Discord.exe"]

    fake_data["webcam"] = []
    fake_data["microphone"] = []
    svc.refresh()
    assert not svc.cameraActive
    assert not svc.micActive
    sip.delete(svc)


def test_scan_consent_apps_reads_registry(monkeypatch: pytest.MonkeyPatch) -> None:
    class FakeKey:
        def __init__(self, path: str) -> None:
            self.path = path

        def __enter__(self) -> FakeKey:
            return self

        def __exit__(self, *_args: object) -> bool:
            return False

    tree: dict[str, list[str]] = {
        rf"{system_utils._CONSENT_BASE}\webcam": ["NonPackaged", "Microsoft.Camera_8wekyb3d8bbwe"],
        rf"{system_utils._CONSENT_BASE}\webcam\NonPackaged": ["C:#Program Files#App#app.exe"],
    }
    stop_values: dict[str, int] = {
        "Microsoft.Camera_8wekyb3d8bbwe": 0,
        "C:#Program Files#App#app.exe": 0,
    }

    def fake_open_key(root: Any, sub_path: str) -> FakeKey:
        if sub_path in tree or sub_path in stop_values:
            return FakeKey(sub_path)
        raise OSError("missing")

    def fake_enum_key(key: FakeKey, idx: int) -> str:
        items = tree.get(key.path, [])
        if idx >= len(items):
            raise OSError("end")
        return items[idx]

    def fake_query_value(key: FakeKey, name: str) -> tuple[int, int]:
        if name == "LastUsedTimeStop" and key.path in stop_values:
            return stop_values[key.path], 11
        raise OSError("missing")

    monkeypatch.setattr(system_utils.winreg, "OpenKey", fake_open_key)
    monkeypatch.setattr(system_utils.winreg, "EnumKey", fake_enum_key)
    monkeypatch.setattr(system_utils.winreg, "QueryValueEx", fake_query_value)

    apps = system_utils._scan_consent_apps("webcam")
    assert "Microsoft.Camera" in apps
    assert "app.exe" in apps


def test_usb_eject_service_lists_and_ignores_invalid_letter(
    qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch
) -> None:
    sample_drives = [
        {
            "letter": "E:",
            "root": "E:\\",
            "label": "FLASH",
            "totalBytes": 16 * 1024**3,
            "freeBytes": 8 * 1024**3,
        }
    ]
    monkeypatch.setattr(system_utils, "list_removable_drives", lambda: sample_drives)
    monkeypatch.setattr(
        system_utils,
        "run_in_worker",
        lambda fn, cb, _msg: cb(fn(), ""),
    )

    svc = UsbEjectService()
    svc.refresh()
    assert svc.drives == sample_drives

    svc.eject("invalid")
    assert svc.status == ""
    sip.delete(svc)
