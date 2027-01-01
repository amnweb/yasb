# pyright: reportPrivateUsage=false

from types import SimpleNamespace
from typing import Any

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QObject, QUrl, pyqtBoundSignal, pyqtSignal
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem, QQuickWindow

from core.qml_types import register_qml_types
from core.services.bluetooth import monitor as bt_monitor_module
from core.services.bluetooth.bluetooth_types import BluetoothStatus, DeviceInfo, DeviceType, ScanResultStatus
from core.services.brightness import control as brightness_module
from core.services.dnd import status as dnd_status_module
from core.services.dnd.dnd_api import DndService
from core.services.microphone import input as mic_module
from core.services.network import wifi as wifi_module
from core.services.network.wlan import ScanStatus, WifiNetwork
from core.services.power_menu import session as power_session_module
from core.services.volume import output as volume_module
from core.widget_files import BUILTIN_WIDGETS_DIR
from settings import QML_IMPORT_PATH
from tests.support.audio import FakeVolume
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait


class FakeOutputService:
    def __init__(self) -> None:
        self.volume = FakeVolume(0.5)
        self.listeners: list[Any] = []
        self.default = "spk"

    def register_widget(self, w: Any) -> None:
        self.listeners.append(w)

    def unregister_widget(self, w: Any) -> None:
        if w in self.listeners:
            self.listeners.remove(w)

    def get_volume_interface(self) -> FakeVolume:
        return self.volume

    def get_speakers(self) -> SimpleNamespace:
        return SimpleNamespace(FriendlyName="Speakers")

    def get_all_devices(self) -> list[tuple[str, str]]:
        return [("spk", "Speakers")]

    def get_default_device_id(self) -> str:
        return self.default

    def set_default_device(self, device_id: str) -> bool:
        self.default = device_id
        return True

    def get_active_audio_sessions(self, *_args: Any) -> list[Any]:
        return []


class FakeInputService:
    def __init__(self) -> None:
        self.volume = FakeVolume(0.6)
        self.listeners: list[Any] = []
        self.default = "mic"

    def register_widget(self, w: Any) -> None:
        self.listeners.append(w)

    def unregister_widget(self, w: Any) -> None:
        if w in self.listeners:
            self.listeners.remove(w)

    def get_microphone_interface(self) -> FakeVolume:
        return self.volume

    def get_microphone(self) -> SimpleNamespace:
        return SimpleNamespace(FriendlyName="Microphone")

    def get_all_devices(self) -> list[tuple[str, str]]:
        return [("mic", "Microphone")]

    def get_default_device_id(self) -> str:
        return self.default

    def set_default_device(self, device_id: str) -> bool:
        self.default = device_id
        return True


class FakeBrightness(QObject):
    brightness_changed = pyqtSignal(int, object)
    contrast_changed = pyqtSignal(int, object)

    def __init__(self) -> None:
        super().__init__()
        self.brightness = 75
        self.hmonitor = 1

    def instance(self, _poll: int) -> FakeBrightness:
        return self

    def get_brightness(self, hmonitor: int) -> int | None:
        return self.brightness if hmonitor else None

    def get_contrast(self, _hmonitor: int) -> int | None:
        return None

    def supports_contrast(self, _hmonitor: int) -> bool:
        return False

    def get_monitors(self) -> list[tuple[int, str]]:
        return [(self.hmonitor, "Display 1")]

    def get_monitor_subtitle(self, _hmonitor: int, index: int = 0) -> str:
        return f"Monitor {index + 1}"

    def set_brightness(self, _hmonitor: int, value: int) -> None:
        self.brightness = value
        self.brightness_changed.emit(self.hmonitor, value)

    def refresh_now(self) -> None:
        pass


class FakeBtManager(QObject):
    scan_started = pyqtSignal()
    scan_completed = pyqtSignal(object, object)
    status_updated = pyqtSignal(object)
    refresh_failed = pyqtSignal(str)
    connection_finished = pyqtSignal(bool, str, object)

    def __init__(self) -> None:
        super().__init__()
        self.has_pending_scan = False
        self.radio_on = True
        self.devices = [
            DeviceInfo(
                "Headphones", "00:00:00:00:00:01", 1, connected=True, paired=True, device_type=DeviceType.HEADPHONES
            )
        ]

    def start(self) -> None:
        self.status_updated.emit(BluetoothStatus(self.radio_on, self.devices))

    def release(self) -> None:
        pass

    def refresh(self) -> None:
        self.status_updated.emit(BluetoothStatus(self.radio_on, self.devices))

    def scan(self) -> None:
        self.scan_completed.emit(ScanResultStatus.SUCCESS, self.devices)

    def set_radio(self, on: bool) -> bool:
        self.radio_on = on
        self.status_updated.emit(BluetoothStatus(on, self.devices if on else []))
        return True


class FakeWlanClient:
    def __init__(self, _callback: Any) -> None:
        pass

    def scan(self) -> ScanStatus:
        return ScanStatus.SUCCESS

    def networks(self, profiles: bool = True) -> list[WifiNetwork]:
        return [WifiNetwork("Home", 80, True, True, profile="Home", auto_connect=True)]

    def close(self) -> None:
        pass


class FakeEvents:
    def __init__(self) -> None:
        self.signals: dict[str, list[pyqtBoundSignal]] = {}

    def register_event(self, event: str, signal: pyqtBoundSignal) -> None:
        self.signals.setdefault(event, []).append(signal)

    def unregister_event(self, event: str, signal: pyqtBoundSignal) -> None:
        if event in self.signals and signal in self.signals[event]:
            self.signals[event].remove(signal)


class FakeDnd:
    MODES = DndService.MODES
    status = "disabled"
    written: list[str] = []

    @classmethod
    def initialize_wnf_listener(cls) -> None:
        pass

    @classmethod
    def get_status(cls) -> str:
        return cls.status

    @classmethod
    def set_status(cls, mode: str) -> None:
        cls.status = mode
        cls.written.append(mode)


class FakePowerOperations:
    def __init__(self) -> None:
        self.calls: list[str] = []

    def lock(self) -> None:
        self.calls.append("lock")

    def signout(self) -> None:
        self.calls.append("signout")

    def sleep(self) -> None:
        self.calls.append("sleep")

    def hibernate(self) -> None:
        self.calls.append("hibernate")

    def restart(self) -> None:
        self.calls.append("restart")

    def shutdown(self) -> None:
        self.calls.append("shutdown")

    def force_restart(self) -> None:
        self.calls.append("force_restart")

    def force_shutdown(self) -> None:
        self.calls.append("force_shutdown")


@pytest.fixture
def control_center_env(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch) -> dict[str, Any]:
    out_svc = FakeOutputService()
    in_svc = FakeInputService()
    bright_svc = FakeBrightness()
    bt_mgr = FakeBtManager()
    events = FakeEvents()
    power_ops = FakePowerOperations()
    FakeDnd.status = "disabled"
    FakeDnd.written = []

    monkeypatch.setattr(volume_module, "AudioOutputService", lambda: out_svc)
    monkeypatch.setattr(mic_module, "AudioInputService", lambda: in_svc)
    monkeypatch.setattr(brightness_module, "BrightnessService", bright_svc)
    monkeypatch.setattr(brightness_module, "MonitorFromRect", lambda _rect: 1)
    monkeypatch.setattr(bt_monitor_module.BluetoothManager, "acquire", classmethod(lambda cls: bt_mgr))
    monkeypatch.setattr(wifi_module, "WlanClient", FakeWlanClient)
    monkeypatch.setattr(wifi_module, "wifi_radio", lambda: None)
    monkeypatch.setattr(dnd_status_module, "EventService", lambda: events)
    monkeypatch.setattr(dnd_status_module, "DndService", FakeDnd)
    monkeypatch.setattr(power_session_module, "PowerOperations", lambda: power_ops)

    return {
        "output": out_svc,
        "input": in_svc,
        "brightness": bright_svc,
        "bluetooth": bt_mgr,
        "dnd": FakeDnd,
        "power": power_ops,
    }


def test_control_center_qml_loads_and_toggles_quick_settings(control_center_env: dict[str, Any]):
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []
    engine.warnings.connect(lambda errs: warnings.extend(e.toString() for e in errs))

    component = QQmlComponent(
        engine, QUrl.fromLocalFile(str(BUILTIN_WIDGETS_DIR / "ControlCenter" / "ControlCenter.qml"))
    )
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [e.toString() for e in component.errors()]
    host = QQuickWindow()
    widget.setParentItem(host.contentItem())
    host.show()
    wait(20)

    menu = widget.findChild(QObject, "menu")
    assert menu is not None

    widget.togglePopup()
    wait(20)
    assert menu.property("visible") is True

    # Toggle Do Not Disturb via quick tile or helper
    panel = menu.property("backdropItem")
    assert isinstance(panel, QQuickItem)
    dnd_tile = find_item(panel, "dndTile")
    bt_tile = find_item(panel, "bluetoothTile")
    wifi_tile = find_item(panel, "wifiTile")
    assert dnd_tile is not None and bt_tile is not None and wifi_tile is not None

    widget.toggleDnd()
    wait(10)
    assert FakeDnd.written[-1] == "priority"

    widget.setOutputVolume(80)
    assert control_center_env["output"].volume.level == pytest.approx(0.8)

    widget.setInputMuted(True)
    assert control_center_env["input"].volume.muted is True

    widget.setBrightness(45)
    assert control_center_env["brightness"].brightness == 45

    widget.toggleBluetooth()
    assert control_center_env["bluetooth"].radio_on is False

    menu.setProperty("expandedSection", "wifi")
    wait(10)
    menu.setProperty("expandedSection", "bluetooth")
    wait(10)

    widget.togglePopup()
    assert not warnings
    sip.delete(widget)
    sip.delete(host)


def test_control_center_power_menu_items_order_and_actions(control_center_env: dict[str, Any]):
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []
    engine.warnings.connect(lambda errs: warnings.extend(e.toString() for e in errs))

    component = QQmlComponent(
        engine, QUrl.fromLocalFile(str(BUILTIN_WIDGETS_DIR / "ControlCenter" / "ControlCenter.qml"))
    )
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [e.toString() for e in component.errors()]
    host = QQuickWindow()
    widget.setParentItem(host.contentItem())
    host.show()
    wait(20)

    settings = widget.property("settings")
    configured = widget.property("configuredPowerItems")
    configured = configured.toVariant() if hasattr(configured, "toVariant") else configured
    assert configured == ["sleep", "hibernate", "restart", "shutdown"]

    # Custom order and invalid action filtered out
    settings.setProperty("powerMenuItems", ["lock", "bogus", "shutdown", "restart"])
    wait(10)
    configured = widget.property("configuredPowerItems")
    configured = configured.toVariant() if hasattr(configured, "toVariant") else configured
    assert configured == ["lock", "shutdown", "restart"]

    widget.togglePopup()
    wait(20)
    menu = widget.findChild(QObject, "menu")
    assert menu is not None
    panel = menu.property("backdropItem")
    assert isinstance(panel, QQuickItem)
    power_btn = find_item(panel, "powerMenuButton")
    assert power_btn is not None and power_btn.property("visible") is True

    power_menu = widget.findChild(QObject, "powerMenu")
    assert power_menu is not None
    assert power_menu.property("count") == 3
    names = [power_menu.itemAt(i).objectName() for i in range(power_menu.property("count"))]
    assert names == ["powerMenuItem-lock", "powerMenuItem-shutdown", "powerMenuItem-restart"]

    widget.runPowerAction("lock")
    assert control_center_env["power"].calls == ["lock"]
    wait(300)
    assert menu.property("visible") is False

    # Unknown action is ignored safely
    widget.runPowerAction("bogus")
    assert control_center_env["power"].calls == ["lock"]

    # Hiding power menu hides button
    settings.setProperty("showPowerMenu", False)
    wait(10)
    assert power_btn.property("visible") is False

    assert not warnings
    sip.delete(widget)
    sip.delete(host)
