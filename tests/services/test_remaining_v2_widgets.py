# pyright: reportPrivateUsage=false

import json
from collections.abc import Callable
from pathlib import Path
from typing import Any

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QObject, QUrl, pyqtSignal
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine, QQmlError
from PyQt6.QtQuick import QQuickItem

from core.qml_types import register_qml_types
from core.services.komorebi import workspaces as workspaces_module
from core.services.komorebi.client import KomorebiClient
from core.services.process.process import Process
from core.utils import file_store as file_store_module
from core.widget_files import BUILTIN_WIDGETS_DIR
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait

PRIMARY = 101


class FakeListener(QObject):
    state_changed = pyqtSignal(object)
    finished = pyqtSignal()

    def __init__(self, made: list[FakeListener]) -> None:
        super().__init__()
        self.started = False
        self.stopped = False
        made.append(self)

    def start(self) -> None:
        self.started = True

    def stop(self) -> None:
        self.stopped = True

    def wait(self, _timeout: int = 0) -> bool:
        return True


def _komorebi_state(
    layout: str = "BSP",
    *,
    paused: bool = False,
    tile: bool = True,
    monocle: bool = False,
    maximized: bool = False,
    stack_windows: list[dict[str, Any]] | None = None,
    focused_stack: int = 0,
) -> dict[str, Any]:
    windows = stack_windows or [
        {"hwnd": 10, "title": "Editor", "exe": "code.exe"},
        {"hwnd": 11, "title": "Terminal", "exe": "wt.exe"},
    ]
    return {
        "monitors": {
            "focused": 0,
            "elements": [
                {
                    "id": PRIMARY,
                    "workspaces": {
                        "focused": 0,
                        "elements": [
                            {
                                "name": "Code",
                                "containers": {
                                    "focused": 0,
                                    "elements": [{"windows": {"elements": windows, "focused": focused_stack}}],
                                },
                                "monocle_container": {"windows": {"elements": windows, "focused": focused_stack}}
                                if monocle
                                else None,
                                "maximized_window": windows[0] if maximized else None,
                                "floating_windows": {"elements": [], "focused": 0},
                                "layout": {"Default": layout},
                                "layer": "Tiling" if tile else "Floating",
                                "tile": tile,
                            }
                        ],
                    },
                }
            ],
        },
        "float_override": False,
        "is_paused": paused,
    }


def _load_widget(name: str, engine: QQmlEngine) -> tuple[QQuickItem, list[str]]:
    register_qml_types()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []

    def collect(errors: list[QQmlError]) -> None:
        warnings.extend(error.toString() for error in errors)

    engine.warnings.connect(collect)
    path = BUILTIN_WIDGETS_DIR / name / f"{name}.qml"
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(path)))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [e.toString() for e in component.errors()]
    return widget, warnings


def _load_widget_from_path(path: Path, engine: QQmlEngine) -> tuple[QQuickItem, list[str]]:
    register_qml_types()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []

    def collect(errors: list[QQmlError]) -> None:
        warnings.extend(error.toString() for error in errors)

    engine.warnings.connect(collect)
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(path)))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [e.toString() for e in component.errors()]
    return widget, warnings


@pytest.fixture
def komorebi_listeners(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch) -> list[FakeListener]:
    made: list[FakeListener] = []
    monkeypatch.setattr(workspaces_module, "_feed", None)
    monkeypatch.setattr(workspaces_module, "KomorebiEventListener", lambda: FakeListener(made))
    monkeypatch.setattr(workspaces_module, "screen_monitor", lambda _name: PRIMARY)
    return made


def test_grouper_collapses_and_persists_state(
    qapp: QGuiApplication, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    config_dir = tmp_path / "config"
    widgets_dir = config_dir / "widgets"
    grouper_dir = widgets_dir / "Grouper"
    grouper_dir.mkdir(parents=True)
    source = BUILTIN_WIDGETS_DIR / "Grouper" / "Grouper.qml"
    target = grouper_dir / "Grouper.qml"
    target.write_text(source.read_text(encoding="utf-8"), encoding="utf-8")

    data_root = tmp_path / "appdata"
    monkeypatch.setattr(file_store_module, "CONFIG_FOLDER", config_dir)
    monkeypatch.setattr(file_store_module, "ADDON_FOLDERS", (widgets_dir,))
    monkeypatch.setattr(file_store_module, "app_data_path", lambda: data_root)

    engine = QQmlEngine()
    widget, warnings = _load_widget_from_path(target, engine)
    assert widget.property("isCollapsed") is False
    assert widget.property("stateFile").endswith("state.json")

    settings = widget.property("settings")
    settings.setProperty("excludeWidgets", ["Clock"])
    assert widget.isChildAllowed("Clock") is True
    assert widget.isChildAllowed("Cpu") is True

    widget.toggleCollapsed()
    wait(10)
    assert widget.property("isCollapsed") is True
    assert widget.isChildAllowed("Clock") is True
    assert widget.isChildAllowed("Cpu") is False

    state_file = Path(widget.property("stateFile"))
    assert state_file.is_file()
    assert json.loads(state_file.read_text(encoding="utf-8")) == {"default": True}
    sip.delete(widget)

    # Reload a fresh Grouper instance and confirm collapsed state was restored
    reloaded, reload_warnings = _load_widget_from_path(target, engine)
    assert reloaded.property("isCollapsed") is True
    assert not warnings
    assert not reload_warnings
    sip.delete(reloaded)


def test_komorebi_active_layout_displays_state_and_dispatches_actions(
    komorebi_listeners: list[FakeListener], monkeypatch: pytest.MonkeyPatch
) -> None:
    actions: list[tuple[Any, ...]] = []
    pending: list[tuple[Callable[[], object], Callable[[object, str], None]]] = []

    monkeypatch.setattr(
        KomorebiClient, "change_layout", lambda _s, m, ws, layout: actions.append(("change_layout", m, ws, layout))
    )
    monkeypatch.setattr(KomorebiClient, "flip_layout", lambda _s, direction: actions.append(("flip_layout", direction)))
    monkeypatch.setattr(workspaces_module, "run_in_worker", lambda work, done, _f: pending.append((work, done)))

    engine = QQmlEngine()
    widget, warnings = _load_widget("KomorebiActiveLayout", engine)
    widget.property("settings").setProperty("hideIfOffline", False)
    assert widget.property("online") is False
    assert widget.property("barText") == "Komorebi Offline"

    komorebi_listeners[0].state_changed.emit(_komorebi_state("VerticalStack"))
    wait(10)
    assert widget.property("online") is True
    assert widget.property("layoutName") == "VerticalStack"
    assert widget.property("barText") == "VerticalStack"

    komorebi_listeners[0].state_changed.emit(_komorebi_state("BSP", monocle=True))
    wait(10)
    assert widget.property("layoutName") == "Monocle"

    komorebi_listeners[0].state_changed.emit(_komorebi_state("BSP", paused=True))
    wait(10)
    assert widget.property("layoutName") == "Paused"

    model = widget.property("model")
    model.changeLayout("Grid")
    model.flipLayout("horizontal")
    while pending:
        work, done = pending.pop(0)
        done(work(), "")

    assert actions == [("change_layout", 0, 0, "grid"), ("flip_layout", "horizontal")]
    assert find_item(widget, "layoutButton") is not None
    assert not warnings
    sip.delete(widget)


def test_komorebi_stack_renders_windows_and_focuses(
    komorebi_listeners: list[FakeListener], monkeypatch: pytest.MonkeyPatch
) -> None:
    actions: list[tuple[Any, ...]] = []
    pending: list[tuple[Callable[[], object], Callable[[object, str], None]]] = []

    monkeypatch.setattr(KomorebiClient, "focus_stack_window", lambda _s, idx: actions.append(("focus", idx)))
    monkeypatch.setattr(KomorebiClient, "cycle_stack", lambda _s, direction: actions.append(("cycle", direction)))
    monkeypatch.setattr(workspaces_module, "run_in_worker", lambda work, done, _f: pending.append((work, done)))

    engine = QQmlEngine()
    widget, warnings = _load_widget("KomorebiStack", engine)
    komorebi_listeners[0].state_changed.emit(_komorebi_state("BSP", focused_stack=1))
    wait(20)

    first = find_item(widget, "stackWindow-0")
    second = find_item(widget, "stackWindow-1")
    assert first is not None and second is not None
    assert first.property("active") is False
    assert second.property("active") is True

    model = widget.property("model")
    model.focusStackWindow(0)
    model.cycleStack(1)
    while pending:
        work, done = pending.pop(0)
        done(work(), "")

    assert actions == [("focus", 0), ("cycle", "next")]
    assert not warnings
    sip.delete(widget)


def test_komorebi_control_builds_shell_free_commands(komorebi_listeners: list[FakeListener]) -> None:
    engine = QQmlEngine()
    widget, warnings = _load_widget("KomorebiControl", engine)
    settings = widget.property("settings")
    settings.setProperty("runWhkd", True)
    settings.setProperty("configPath", "C:/Users/test/komorebi.json")

    start_args = list(widget.buildCommand("start", True).toVariant())
    stop_args = list(widget.buildCommand("stop", False).toVariant())
    assert start_args == ["komorebic.exe", "start", "--whkd", "--config=C:/Users/test/komorebi.json"]
    assert stop_args == ["komorebic.exe", "stop", "--whkd"]

    procs = widget.findChildren(Process)
    assert len(procs) == 3
    assert all(proc.property("shell") is False for proc in procs)

    komorebi_listeners[0].state_changed.emit(_komorebi_state("BSP"))
    wait(10)
    assert widget.property("connected") is True
    assert widget.property("stateLabel") == "Running"
    assert not warnings
    sip.delete(widget)
