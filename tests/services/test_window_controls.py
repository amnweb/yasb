import copy
from typing import Any

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem

from core.events.service import EventService
from core.events.win32 import WinEvent
from core.qml_types import register_qml_types
from core.services.active_window import controls as controls_module
from core.services.active_window.controls import WindowControls
from core.utils.win32 import event_listener
from core.utils.win32.constants import (
    HSHELL_MONITORCHANGED,
    HSHELL_RUDEAPPACTIVATED,
    HSHELL_WINDOWACTIVATED,
    HSHELL_WINDOWDESTROYED,
)
from core.utils.win32.shell_hook import shell_event
from core.widget_files import BUILTIN_WIDGETS_DIR
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait

SCREEN = "\\\\.\\DISPLAY1"


def _window(
    hwnd: int,
    title: str = "Editor",
    *,
    class_name: str = "AppWindow",
    process: str = "code.exe",
    pid: int = 2000,
    monitor_hwnd: int = 1,
) -> dict[str, Any]:
    return {
        "hwnd": hwnd,
        "title": title,
        "class_name": class_name,
        "process": {"name": process, "pid": pid, "path": ""},
        "monitor_hwnd": monitor_hwnd,
        "monitor_info": {"device": SCREEN},
    }


class FakeDesktop:
    def __init__(self) -> None:
        self.windows: dict[int, dict[str, Any]] = {}
        self.maximized: dict[int, bool] = {}
        self.foreground = 0
        self.actions: list[tuple[str, int]] = []

    def focus(self, window: dict[str, Any], *, maximized: bool = False) -> None:
        hwnd = window["hwnd"]
        self.windows[hwnd] = window
        self.maximized[hwnd] = maximized
        self.foreground = hwnd
        shell_event(HSHELL_WINDOWACTIVATED).emit(hwnd)


@pytest.fixture
def desktop(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch) -> FakeDesktop:
    desk = FakeDesktop()

    monkeypatch.setattr(event_listener, "ensure_system_event_listener", lambda: None)
    monkeypatch.setattr(controls_module, "GetForegroundWindow", lambda: desk.foreground)
    monkeypatch.setattr(controls_module, "get_hwnd_info", lambda hwnd: copy.deepcopy(desk.windows.get(hwnd)))
    monkeypatch.setattr(controls_module, "get_app_name_from_pid", lambda pid: f"App {pid}")
    monkeypatch.setattr(controls_module, "is_window_maximized", lambda hwnd: desk.maximized.get(hwnd, False))
    monkeypatch.setattr(controls_module, "screen_monitor", lambda name: 1 if name == "DISPLAY1" else 2)
    monkeypatch.setattr(controls_module, "minimize_window", lambda hwnd: desk.actions.append(("minimize", hwnd)))
    monkeypatch.setattr(
        controls_module,
        "maximize_window",
        lambda hwnd: (desk.maximized.__setitem__(hwnd, True), desk.actions.append(("maximize", hwnd))),
    )
    monkeypatch.setattr(
        controls_module,
        "restore_window",
        lambda hwnd: (desk.maximized.__setitem__(hwnd, False), desk.actions.append(("restore", hwnd))),
    )
    monkeypatch.setattr(controls_module, "close_application", lambda hwnd: desk.actions.append(("close", hwnd)))
    monkeypatch.setattr(controls_module, "set_foreground", lambda hwnd: desk.actions.append(("foreground", hwnd)))
    return desk


def test_window_controls_tracks_foreground_and_runs_actions(desktop: FakeDesktop):
    controls = WindowControls()
    wait(10)
    assert not controls.property("hasWindow")

    desktop.focus(_window(10, "Code", pid=42), maximized=False)
    assert controls.property("hasWindow")
    assert controls.property("hwnd") == 10
    assert not controls.property("maximized")
    assert controls.property("appName") == "App 42"

    # YASB's own bar taking focus preserves the tracked window
    desktop.focus(_window(99, "Yasb", pid=controls_module.CURRENT_PROCESS_ID))
    assert controls.property("hwnd") == 10

    # Maximize toggles to maximized, then restores
    controls.maximize()
    assert controls.property("maximized")
    controls.maximize()
    assert not controls.property("maximized")

    # External location change updates maximized state
    desktop.maximized[10] = True
    EventService().emit_event(WinEvent.EventObjectLocationChange, 10, WinEvent.EventObjectLocationChange)
    assert controls.property("maximized")

    controls.minimize()
    controls.close()
    assert desktop.actions == [
        ("foreground", 10),
        ("maximize", 10),
        ("foreground", 10),
        ("restore", 10),
        ("minimize", 10),
        ("close", 10),
    ]

    # Desktop/ignored window clears active controls
    desktop.focus(_window(20, "Program Manager", class_name="WorkerW"))
    assert not controls.property("hasWindow")

    # Rude activation + destroy
    desktop.focus(_window(30, "Game"))
    shell_event(HSHELL_RUDEAPPACTIVATED).emit(30)
    assert controls.property("hwnd") == 30
    desktop.foreground = 0
    shell_event(HSHELL_WINDOWDESTROYED).emit(30)
    assert not controls.property("hasWindow")


def test_window_controls_monitor_exclusive(desktop: FakeDesktop):
    controls = WindowControls()
    controls.setProperty("screenName", "DISPLAY1")
    controls.setProperty("monitorExclusive", True)
    wait(10)

    desktop.focus(_window(11, "OnScreen1", monitor_hwnd=1))
    assert controls.property("hasWindow")

    desktop.windows[11]["monitor_hwnd"] = 2
    shell_event(HSHELL_MONITORCHANGED).emit(11)
    assert not controls.property("hasWindow")


def test_window_controls_qml_buttons_and_state(desktop: FakeDesktop):
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []
    engine.warnings.connect(lambda errors: warnings.extend(e.toString() for e in errors))

    component = QQmlComponent(
        engine, QUrl.fromLocalFile(str(BUILTIN_WIDGETS_DIR / "WindowControls" / "WindowControls.qml"))
    )
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [error.toString() for error in component.errors()]
    try:
        wait(10)
        assert not widget.property("shown")

        settings = widget.property("settings")
        settings.setProperty("showAppName", True)
        settings.setProperty("maximizeIcon", "MAX")
        settings.setProperty("restoreIcon", "RES")

        desktop.focus(_window(55, "Browser", pid=77), maximized=False)
        assert widget.property("shown")
        app_label = find_item(widget, "appName")
        assert app_label is not None and app_label.property("text") == "App 77"

        max_btn = find_item(widget, "btn-maximize")
        assert max_btn is not None
        assert max_btn.property("iconText") == "MAX"
        max_btn.metaObject().invokeMethod(max_btn, "trigger")
        assert max_btn.property("iconText") == "RES"

        min_btn = find_item(widget, "btn-minimize")
        close_btn = find_item(widget, "btn-close")
        assert min_btn is not None and close_btn is not None
        min_btn.metaObject().invokeMethod(min_btn, "trigger")
        close_btn.metaObject().invokeMethod(close_btn, "trigger")
        assert ("minimize", 55) in desktop.actions
        assert ("close", 55) in desktop.actions
        assert not warnings
    finally:
        sip.delete(widget)


def test_window_controls_lazy_app_name_pid_reuse_and_gone_while_yasb_focused(
    desktop: FakeDesktop, monkeypatch: pytest.MonkeyPatch
):
    app_name_calls: list[int] = []
    monkeypatch.setattr(
        controls_module,
        "get_app_name_from_pid",
        lambda pid: (app_name_calls.append(pid), f"App {pid}")[1],
    )

    controls = WindowControls()
    wait(10)
    desktop.focus(_window(10, "Editor", process="code.exe", pid=42))
    assert controls.property("hwnd") == 10
    # Lazy: appName not queried until read
    assert app_name_calls == []
    assert controls.property("appName") == "App 42"
    assert app_name_calls == [42]

    # PID reused by a different executable invalidates cached appName
    monkeypatch.setattr(controls_module, "get_app_name_from_pid", lambda pid: (app_name_calls.append(pid), "NewApp")[1])
    desktop.focus(_window(11, "Terminal", process="wt.exe", pid=42))
    assert controls.property("appName") == "NewApp"
    assert app_name_calls == [42, 42]

    # Window destroyed while YASB bar is foreground clears tracked HWND
    desktop.windows[99] = _window(99, "Yasb", pid=controls_module.CURRENT_PROCESS_ID)
    desktop.foreground = 99
    shell_event(HSHELL_WINDOWDESTROYED).emit(11)
    assert not controls.property("hasWindow")
    assert controls.property("hwnd") == 0


def test_window_controls_qml_skips_app_name_when_hidden(desktop: FakeDesktop, monkeypatch: pytest.MonkeyPatch):
    app_name_calls: list[int] = []
    monkeypatch.setattr(
        controls_module,
        "get_app_name_from_pid",
        lambda pid: (app_name_calls.append(pid), f"App {pid}")[1],
    )

    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []
    engine.warnings.connect(lambda errors: warnings.extend(e.toString() for e in errors))

    component = QQmlComponent(
        engine, QUrl.fromLocalFile(str(BUILTIN_WIDGETS_DIR / "WindowControls" / "WindowControls.qml"))
    )
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [error.toString() for error in component.errors()]
    try:
        wait(10)
        desktop.focus(_window(55, "Browser", pid=77))
        assert widget.property("shown")
        assert app_name_calls == []
        assert not warnings
    finally:
        sip.delete(widget)
