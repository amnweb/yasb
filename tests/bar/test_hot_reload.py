import logging
import os
import shutil
import sys
import time
from collections.abc import Callable, Iterator
from ctypes import byref, windll
from ctypes.wintypes import DWORD, HANDLE
from pathlib import Path
from types import SimpleNamespace, TracebackType
from typing import Any, cast
from unittest.mock import Mock

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QEventLoop, QTimer
from PyQt6.QtGui import QColor, QGuiApplication
from PyQt6.QtQml import QQmlEngine

from core import widget_files
from core.app import watcher
from core.app.watcher import FileModifiedEventHandler
from core.bar import manager as bar_manager
from core.bar import window
from core.bar.hotkeys import widget_items
from core.bar.manager import QML_RELOAD_DELAY_MS, BarManager
from core.bar.window import BAR_QML, BarWindow
from core.qml_types import register_qml_types
from core.validation.config import YasbConfig
from settings import QML_IMPORT_PATH
from tests.support.qt import find_item, wait
from tests.support.widgets import write_widget

type MakeManager = Callable[..., BarManager]


@pytest.fixture
def folder(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> Path:
    (tmp_path / "widgets").mkdir()
    (tmp_path / "bars").mkdir()
    monkeypatch.setattr(widget_files, "USER_WIDGETS_DIR", tmp_path / "widgets")
    monkeypatch.setattr(widget_files, "BUILTIN_WIDGETS_DIR", tmp_path / "builtin")
    return tmp_path


@pytest.fixture(autouse=True)
def alerts(monkeypatch: pytest.MonkeyPatch) -> list[str]:
    titles: list[str] = []

    def alert(title: str, message: str, details: str = "") -> None:
        titles.append(title)

    for module in (widget_files, window, bar_manager):
        monkeypatch.setattr(module, "show_alert", alert)
    return titles


@pytest.fixture
def make_manager(qapp: QGuiApplication, fake_app_bar: None) -> Iterator[MakeManager]:
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    managers: list[BarManager] = []

    def make(**bars: dict[str, Any]) -> BarManager:
        manager = BarManager(YasbConfig.model_validate({"bars": bars}), engine)
        manager.initialize_bars()
        managers.append(manager)
        return manager

    yield make
    for manager in managers:
        manager.close_bars()
    # Deleted here, after the bars' items it created; left to Python, the garbage collector can delete it on any thread
    sip.delete(engine)


def _widget(folder: Path, name: str, text: str) -> Path:
    source = (
        f'import QtQuick\n\nText {{\n    objectName: "{name}"\n    property Item bar: null\n    text: "{text}"\n}}\n'
    )
    return write_widget(folder / "widgets", name, source)


def _bar_file(folder: Path, color: str) -> Path:
    path = folder / "bars" / "top.qml"
    path.write_text(f'import Yasb.Bar\n\nBar {{\n    color: "{color}"\n}}\n')
    return path


def _changed(manager: BarManager, path: Path) -> None:
    manager.qml_changed.emit(str(path))
    wait(QML_RELOAD_DELAY_MS + 200)


def _text(bar: BarWindow, name: str) -> str | None:
    assert bar.item is not None
    item = find_item(bar.item, name)
    return None if item is None else item.property("text")


def _color(bar: BarWindow) -> QColor:
    assert bar.item is not None
    return bar.item.property("color")


def _text_color(bar: BarWindow) -> QColor:
    assert bar.item is not None
    return bar.item.property("theme").property("colors").property("text")


def test_editing_the_bar_file_reloads_it_in_the_same_window(make_manager: MakeManager, folder: Path):
    path = _bar_file(folder, "#ff0000")
    manager = make_manager(top={"layout": str(path)})
    bar = manager.bars[0]
    window, before = bar.hwnd, bar.item

    _bar_file(folder, "#0000ff")
    _changed(manager, path)
    assert bar.item is not before
    assert _color(bar) == QColor("#0000ff")
    assert bar.hwnd == window


def _save_config(manager: BarManager, monkeypatch: pytest.MonkeyPatch, **bars: dict[str, Any]) -> None:
    monkeypatch.setattr(bar_manager, "get_config", Mock(return_value=YasbConfig.model_validate({"bars": bars})))
    manager.config_modified.emit()


def test_changed_widgets_reload_in_the_same_window(
    make_manager: MakeManager, folder: Path, monkeypatch: pytest.MonkeyPatch
):
    for name in "abc":
        _widget(folder, name, name)
    side = {"edge": "left", "widgets": {"left": ["a"]}}
    manager = make_manager(top={"widgets": {"left": ["a", "b"]}}, side=side)
    before, side_item = list(manager.bars), manager.bars[1].item

    for left in (["b", "a"], ["c", "b"]):
        _save_config(manager, monkeypatch, top={"widgets": {"left": left}}, side=side)
        assert manager.bars == before and manager.bars[1].item is side_item
        assert before[0].item is not None
        assert [name for name, _ in widget_items(before[0].item)] == left

    _save_config(manager, monkeypatch, top={"always_on_top": True, "widgets": {"left": ["c", "b"]}}, side=side)
    assert manager.bars[0] is not before[0]


def test_a_changed_size_and_position_apply_in_the_same_window(
    make_manager: MakeManager, folder: Path, monkeypatch: pytest.MonkeyPatch
):
    manager = make_manager(top={}, other={"edge": "bottom"})
    before, other_item = list(manager.bars), manager.bars[1].item
    changed = {"edge": "left", "align": "top", "length": 300, "thickness": 50, "margin": {"left": 7}}
    _save_config(manager, monkeypatch, top=changed, other={"edge": "bottom"})
    assert manager.bars == before and manager.bars[1].item is other_item
    assert before[0].geometry().getRect() == (7, 0, 50, 300)
    assert before[0].item is not None and before[0].item.property("vertical") is True


@pytest.mark.parametrize("shown", [True, False])
def test_a_config_change_reserves_space_only_for_a_shown_bar(
    make_manager: MakeManager, folder: Path, monkeypatch: pytest.MonkeyPatch, shown: bool
):
    bar = {"reserve_space": True, "animation": {"type": "none"}}
    manager = make_manager(top=bar)
    if not shown:
        manager.bars[0].handle_cli("hide", "")
    update = Mock()
    monkeypatch.setattr(manager.bars[0], "update_app_bar", update)
    _save_config(manager, monkeypatch, top={**bar, "thickness": 60})
    assert manager.bars[0].height() == 60
    assert update.called == shown

    update.reset_mock()
    _save_config(manager, monkeypatch, top={**bar, "thickness": 60, "widgets": {"left": []}})
    assert not update.called


def test_a_changed_size_stays_after_the_bar_was_hidden(
    make_manager: MakeManager, folder: Path, monkeypatch: pytest.MonkeyPatch
):
    manager = make_manager(top={"animation": {"type": "slide", "duration": 20}})
    bar = manager.bars[0]
    wait(80)
    for action in ("hide", "show"):
        bar.handle_cli(action, "")
        wait(80)
    _save_config(manager, monkeypatch, top={"thickness": 70, "animation": {"type": "fade", "duration": 20}})
    for action in ("hide", "show"):
        bar.handle_cli(action, "")
        wait(80)
    assert bar.height() == 70


def test_widgets_in_slots_the_layout_lacks_are_reported_once(
    make_manager: MakeManager, folder: Path, alerts: list[str], monkeypatch: pytest.MonkeyPatch
):
    monkeypatch.setattr(window, "USER_LAYOUTS_DIR", folder / "bars")
    file = _widget(folder, "a", "a")
    make_manager(good={"widgets": {"left": ["a"], "tray": []}}, broken={"layout": "none", "widgets": {"tray": ["a"]}})
    assert alerts == ["Failed to load the layout of bar 'broken'"]
    alerts.clear()

    bar = {"screens": ["**"], "widgets": {"tray": ["a"]}}
    manager = make_manager(one=bar, two=bar)
    assert alerts == ["Some widgets aren't shown"]
    _widget(folder, "a", "b")
    _changed(manager, file)
    assert len(alerts) == 1


def test_a_broken_bar_file_keeps_the_current_bar(
    make_manager: MakeManager, folder: Path, alerts: list[str], caplog: pytest.LogCaptureFixture
):
    path = _bar_file(folder, "#ff0000")
    manager = make_manager(top={"layout": str(path)})
    bar = manager.bars[0]
    before = bar.item

    path.write_text("import Yasb.Bar\n\nBar {\n")
    with caplog.at_level(logging.ERROR):
        _changed(manager, path)
    assert bar.item is before
    assert _color(bar) == QColor("#ff0000")
    assert f"{path} has errors, bars keep the current version" in caplog.text
    assert alerts == ["A QML file has errors"]

    _bar_file(folder, "#00ff00")
    _changed(manager, path)
    assert _color(bar) == QColor("#00ff00")


def test_a_bar_file_that_is_not_a_bar_keeps_the_current_bar(
    make_manager: MakeManager, folder: Path, alerts: list[str], caplog: pytest.LogCaptureFixture
):
    path = _bar_file(folder, "#ff0000")
    manager = make_manager(top={"layout": str(path)})
    bar = manager.bars[0]
    before = bar.item

    path.write_text("import QtQuick\n\nItem {}\n")
    with caplog.at_level(logging.ERROR):
        _changed(manager, path)
    assert bar.item is before
    assert "Bar top kept its current content" in caplog.text
    assert alerts == ["Failed to reload the layout of bar 'top'"]


def test_widget_edits_apply_while_the_bar_file_is_broken(make_manager: MakeManager, folder: Path):
    bar_path = _bar_file(folder, "#ff0000")
    widget_path = _widget(folder, "a", "one")
    manager = make_manager(top={"layout": str(bar_path), "widgets": {"left": ["a"]}})
    bar = manager.bars[0]

    bar_path.write_text("import Yasb.Bar\n\nBar {\n")
    _changed(manager, bar_path)
    _widget(folder, "a", "two")
    _changed(manager, widget_path)
    assert _text(bar, "a") == "two"
    assert _color(bar) == QColor("#ff0000")


def test_widget_edits_apply_to_the_built_in_fallback(make_manager: MakeManager, folder: Path):
    bar_path = folder / "bars" / "broken.qml"
    bar_path.write_text("import Yasb.Bar\n\nBar {\n")
    widget_path = _widget(folder, "a", "one")
    manager = make_manager(top={"layout": str(bar_path), "widgets": {"left": ["a"]}})
    bar = manager.bars[0]
    assert bar.shown_file == BAR_QML

    _widget(folder, "a", "two")
    _changed(manager, widget_path)
    assert _text(bar, "a") == "two"
    assert bar.shown_file == BAR_QML


def test_a_layout_is_found_by_name_in_the_layouts_folder(
    make_manager: MakeManager, folder: Path, monkeypatch: pytest.MonkeyPatch
):
    layouts = folder / "layouts"
    layouts.mkdir()
    monkeypatch.setattr(window, "USER_LAYOUTS_DIR", layouts)
    (layouts / "Islands.qml").write_text('import Yasb.Bar\n\nBar {\n    color: "#00ff00"\n}\n')
    manager = make_manager(named={"layout": "islands"}, builtin={"layout": "DEFAULT"})
    named, builtin = manager.bars
    # In the case it has on disk, which QML needs
    assert str(named.bar_file) == str(layouts / "Islands.qml")
    assert _color(named) == QColor("#00ff00")
    assert builtin.bar_file == BAR_QML


def test_a_layout_added_while_the_bar_runs_is_found(
    make_manager: MakeManager, folder: Path, alerts: list[str], monkeypatch: pytest.MonkeyPatch
):
    monkeypatch.setattr(window, "USER_LAYOUTS_DIR", folder / "bars")
    _bar_file(folder, "#111111")
    manager = make_manager(main={"layout": "top"})
    (folder / "bars" / "new.qml").write_text('import Yasb.Bar\n\nBar {\n    color: "#222222"\n}\n')
    config = YasbConfig.model_validate({"bars": {"main": {"layout": "new"}}})
    monkeypatch.setattr(bar_manager, "get_config", Mock(return_value=config))
    manager.on_config_modified()
    assert _color(manager.bars[0]) == QColor("#222222") and alerts == []


def test_qml_files_no_bar_loads_are_left_alone(
    make_manager: MakeManager, folder: Path, alerts: list[str], caplog: pytest.LogCaptureFixture
):
    path = _bar_file(folder, "#ff0000")
    manager = make_manager(top={"layout": str(path)})
    bar = manager.bars[0]
    before = bar.item

    # Not a layout, theme or widget of any bar: not even compiled
    other = folder / "bars" / "other.qml"
    other.write_text("import Yasb.Bar\n\nBar {\n")
    with caplog.at_level(logging.ERROR):
        _changed(manager, other)
    assert bar.item is before
    assert alerts == [] and "has errors" not in caplog.text
    assert not manager.uses_file(str(other))
    assert manager.uses_file(str(path)) and manager.uses_file(str(folder / "widgets" / "a" / "a.qml"))


def test_editing_a_widget_reloads_only_the_bars_using_it(make_manager: MakeManager, folder: Path):
    path = _widget(folder, "a", "one")
    _widget(folder, "b", "other")
    manager = make_manager(first={"widgets": {"left": ["a"]}}, second={"widgets": {"left": ["b"]}})
    first, second = manager.bars
    untouched = second.item

    _widget(folder, "a", "two")
    _changed(manager, path)
    assert _text(first, "a") == "two"
    assert second.item is untouched


def _theme_source(text: str) -> str:
    return f'import Yasb.Themes\n\nTheme {{\n    colors.text: "{text}"\n}}\n'


def test_editing_a_theme_swaps_it_into_the_bars_using_it(
    make_manager: MakeManager, folder: Path, alerts: list[str], monkeypatch: pytest.MonkeyPatch
):
    theme = folder / "wal.qml"
    theme.write_text(_theme_source("#ff0000"))
    manager = make_manager(top={"theme": str(theme)}, other={})
    bar, other = manager.bars
    before, untouched = bar.item, other.item
    restarts: list[list[BarWindow]] = []
    monkeypatch.setattr(manager.hotkeys, "restart", restarts.append)
    assert _text_color(bar) == QColor("#ff0000")

    theme.write_text(_theme_source("#00ff00"))
    _changed(manager, theme)
    assert _text_color(bar) == QColor("#00ff00")
    # Not built again, so its widgets keep any window they opened, and their hotkeys
    assert bar.item is before
    assert other.item is untouched
    assert restarts == []

    theme.write_text("import Yasb.Themes\n\nTheme {\n")
    _changed(manager, theme)
    assert _text_color(bar) == QColor("#00ff00")
    assert alerts == ["A QML file has errors"]


def test_a_broken_widget_keeps_the_current_version(
    make_manager: MakeManager, folder: Path, alerts: list[str], caplog: pytest.LogCaptureFixture
):
    path = _widget(folder, "a", "one")
    manager = make_manager(top={"widgets": {"left": ["a"]}})
    bar = manager.bars[0]
    before = bar.item

    path.write_text("import QtQuick\n\nText {\n")
    with caplog.at_level(logging.ERROR):
        _changed(manager, path)
    assert bar.item is before
    assert _text(bar, "a") == "one"
    assert f"{path} has errors, bars keep the current version" in caplog.text
    assert alerts == ["A QML file has errors"]

    _widget(folder, "a", "fixed")
    _changed(manager, path)
    assert _text(bar, "a") == "fixed"


def test_a_broken_widget_at_startup_is_reported(make_manager: MakeManager, folder: Path, alerts: list[str]):
    write_widget(folder / "widgets", "a", "import QtQuick\n\nText {\n")
    _widget(folder, "b", "fine")
    bar = make_manager(top={"widgets": {"left": ["a", "b"]}}).bars[0]
    assert alerts == ["Some widgets could not load"]
    assert _text(bar, "b") == "fine"


def test_a_widget_file_added_later_shows_up(make_manager: MakeManager, folder: Path):
    manager = make_manager(top={"widgets": {"left": ["late"]}})
    bar = manager.bars[0]
    assert _text(bar, "late") is None

    _changed(manager, _widget(folder, "late", "here"))
    assert _text(bar, "late") == "here"


class _Signal:
    def __init__(self) -> None:
        self.calls: list[tuple[Any, ...]] = []
        self.slots: list[Callable[..., None]] = []

    def connect(self, slot: Callable[..., None]) -> None:
        self.slots.append(slot)

    def emit(self, *args: Any) -> None:
        self.calls.append(args)
        for slot in self.slots:
            slot(*args)


def _handler(
    uses_file: Callable[[str], bool] = lambda _path: True, named_files: set[Path] | None = None
) -> tuple[FileModifiedEventHandler, _Signal, _Signal]:
    qml_changed, config_modified = _Signal(), _Signal()
    manager = SimpleNamespace(
        qml_changed=qml_changed,
        config_modified=config_modified,
        uses_file=uses_file,
        named_files=lambda: named_files or set(),
    )
    return FileModifiedEventHandler(cast(Any, manager)), qml_changed, config_modified


def test_the_watcher_passes_qml_changes_on(tmp_path: Path):
    handler, qml_changed, config_modified = _handler()
    handler.file_changed(str(tmp_path / "bar.qml"))
    # A rename, which Windows reports as the old name and the new
    handler.file_changed(str(tmp_path / "bar.qml.tmp"))
    handler.file_changed(str(tmp_path / "widgets" / "clock.qml"))
    handler.file_changed(str(tmp_path / "yasb.log"))
    assert qml_changed.calls == [(str(tmp_path / "bar.qml"),), (str(tmp_path / "widgets" / "clock.qml"),)]
    assert config_modified.calls == []


def test_the_watcher_does_not_read_a_qml_file_no_bar_loads(tmp_path: Path, monkeypatch: pytest.MonkeyPatch):
    used = tmp_path / "widgets" / "Clock" / "Clock.qml"
    backup = tmp_path / "themes" / "old.qml"
    handler, qml_changed, _ = _handler(uses_file=lambda path: path == str(used))
    read: list[str] = []

    def file_hash(path: str) -> None:
        read.append(path)

    monkeypatch.setattr(handler, "_file_hash", file_hash)
    handler.file_changed(str(backup))
    handler.file_changed(str(used))
    assert read == [str(used)]
    assert qml_changed.calls == [(str(used),)]


def test_the_watcher_skips_a_qml_event_without_new_content(tmp_path: Path):
    handler, qml_changed, _ = _handler()
    path = tmp_path / "clock.qml"
    path.write_text("Text {}\n")
    handler.file_changed(str(path))
    handler.file_changed(str(path))
    assert len(qml_changed.calls) == 1

    path.write_text('Text { text: "x" }\n')
    handler.file_changed(str(path))
    assert len(qml_changed.calls) == 2


def test_the_watcher_reloads_only_the_real_config_file(tmp_path: Path, monkeypatch: pytest.MonkeyPatch):
    config = tmp_path / "config.yaml"
    other = tmp_path / "widgets" / "config.yaml"
    monkeypatch.setattr(watcher, "get_config_path", lambda: str(config))
    handler, _, config_modified = _handler()
    other.parent.mkdir()
    other.write_text("bars: {}\n")
    config.write_text("bars: {}\n")

    handler.file_changed(str(other))
    assert config_modified.calls == []
    handler.file_changed(str(config))
    assert config_modified.calls == [()]


def _wait_for(done: Callable[[], bool], timeout_ms: int = 3000) -> None:
    loop = QEventLoop()
    timer = QTimer()
    timer.timeout.connect(lambda: loop.quit() if done() else None)
    timer.start(10)
    QTimer.singleShot(timeout_ms, loop.quit)
    loop.exec()
    timer.stop()


@pytest.fixture
def watch(qapp: QGuiApplication) -> Iterator[Callable[..., list[str]]]:
    """Starts a FolderWatch on a folder and gives the list of paths it reports. Every watch is closed after the test."""
    watches: list[watcher.FolderWatch] = []

    def start(folder: Path, *, recursive: bool = True) -> list[str]:
        changed: list[str] = []
        watches.append(watcher.FolderWatch(folder, recursive=recursive, on_change=changed.append))
        return changed

    yield start
    for folder_watch in watches:
        folder_watch.close()


def test_the_folder_watch_reports_files_in_subfolders_and_closes_at_once(tmp_path: Path, qapp: QGuiApplication):
    changed: list[str] = []
    (tmp_path / "widgets" / "Clock").mkdir(parents=True)
    watch = watcher.FolderWatch(tmp_path, recursive=True, on_change=changed.append)
    try:
        clock = tmp_path / "widgets" / "Clock" / "Clock.qml"
        clock.write_text("Text {}\n")
        _wait_for(lambda: str(clock) in changed)
        assert str(clock) in changed
    finally:
        start = time.monotonic()
        watch.close()
        assert time.monotonic() - start < 0.1


def test_the_folder_watch_reports_every_file_of_a_burst_by_its_name(tmp_path: Path, watch: Callable[..., list[str]]):
    changed = watch(tmp_path)
    files = [tmp_path / f"Widget{i}.qml" for i in range(20)] + [tmp_path / "Čas €😀.qml"]
    for file in files:
        file.write_text("Text {}\n")
    _wait_for(lambda: all(str(file) in changed for file in files))
    assert [file for file in files if str(file) not in changed] == []


def test_the_folder_watch_leaves_out_a_folder_written_to_by_its_files(tmp_path: Path, watch: Callable[..., list[str]]):
    (tmp_path / "widgets" / "Clock").mkdir(parents=True)
    changed = watch(tmp_path)
    (tmp_path / "widgets" / "Clock" / "Clock.qml").write_text("Text {}\n")
    # Windows reports the folder as written to once the next file in it changes
    (tmp_path / "widgets" / "Clock" / "Clock.json").write_text("{}")
    # It reports changes in order, so the folder's own change comes before this one
    last = tmp_path / "Last.qml"
    last.write_text("")
    _wait_for(lambda: str(last) in changed)
    assert str(tmp_path / "widgets" / "Clock" / "Clock.qml") in changed
    assert str(tmp_path / "widgets" / "Clock") not in changed
    assert str(tmp_path / "widgets") not in changed


def test_the_folder_watch_reports_a_save_by_rename_and_a_delete(tmp_path: Path, watch: Callable[..., list[str]]):
    clock, old = tmp_path / "Clock.qml", tmp_path / "Old.qml"
    clock.write_text("Text {}\n")
    old.write_text("Text {}\n")
    changed = watch(tmp_path)
    # Some editors save by writing a new file and renaming it over the old one
    temp = tmp_path / "Clock.qml.tmp"
    temp.write_text('Text { text: "x" }\n')
    os.replace(temp, clock)
    old.unlink()
    _wait_for(lambda: str(clock) in changed and str(old) in changed)
    assert str(clock) in changed
    assert str(old) in changed


def test_the_folder_watch_reports_a_folder_moved_in(tmp_path: Path, watch: Callable[..., list[str]]):
    config = tmp_path / "config"
    (config / "widgets").mkdir(parents=True)
    late = tmp_path / "Late"
    late.mkdir()
    (late / "Late.qml").write_text("Text {}\n")
    changed = watch(config)
    late.rename(config / "widgets" / "Late")
    _wait_for(lambda: str(config / "widgets" / "Late") in changed)
    # Only the folder is reported, FileModifiedEventHandler looks through it
    assert str(config / "widgets" / "Late") in changed


def test_the_folder_watch_without_subfolders_leaves_them_out(tmp_path: Path, watch: Callable[..., list[str]]):
    (tmp_path / "sub").mkdir()
    changed = watch(tmp_path, recursive=False)
    (tmp_path / "sub" / "Inner.qml").write_text("")
    top = tmp_path / "Top.qml"
    top.write_text("")
    _wait_for(lambda: str(top) in changed)
    assert str(top) in changed
    assert str(tmp_path / "sub" / "Inner.qml") not in changed


def test_the_folder_watch_names_its_folder_when_windows_cannot_list_the_changes(
    tmp_path: Path, watch: Callable[..., list[str]], monkeypatch: pytest.MonkeyPatch
):
    # Room for about two changes, so 50 at once are too many to list
    monkeypatch.setattr(watcher, "_BUFFER_SIZE", 64)
    changed = watch(tmp_path)
    for i in range(50):
        (tmp_path / f"Widget{i}.qml").write_text("")
    _wait_for(lambda: str(tmp_path) in changed)
    assert str(tmp_path) in changed


def test_the_folder_watch_goes_on_after_the_callback_fails(
    tmp_path: Path, qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch
):
    errors: list[BaseException] = []
    changed: list[str] = []

    # YASB logs an error raised in a callback, and goes on
    def excepthook(_type: type[BaseException], value: BaseException, _traceback: TracebackType | None) -> None:
        errors.append(value)

    def on_change(path: str) -> None:
        changed.append(path)
        if len(changed) == 1:
            raise RuntimeError("broken")

    monkeypatch.setattr(sys, "excepthook", excepthook)
    folder_watch = watcher.FolderWatch(tmp_path, recursive=False, on_change=on_change)
    try:
        (tmp_path / "First.qml").write_text("")
        _wait_for(lambda: bool(errors))
        second = tmp_path / "Second.qml"
        second.write_text("")
        _wait_for(lambda: str(second) in changed)
        assert [str(error) for error in errors] == ["broken"]
        assert str(second) in changed
    finally:
        folder_watch.close()


def test_the_folder_watch_stops_when_its_folder_is_deleted(
    tmp_path: Path, qapp: QGuiApplication, caplog: pytest.LogCaptureFixture
):
    folder = tmp_path / "config"
    folder.mkdir()
    changed: list[str] = []
    folder_watch = watcher.FolderWatch(folder, recursive=True, on_change=changed.append)
    shutil.rmtree(folder)
    _wait_for(lambda: "Stopped watching" in caplog.text)
    assert "Stopped watching" in caplog.text
    # The watch closed itself, and closing it again is fine
    folder_watch.close()


def test_the_folder_watch_refuses_a_missing_folder(tmp_path: Path, qapp: QGuiApplication):
    with pytest.raises(OSError):
        watcher.FolderWatch(tmp_path / "missing", recursive=True, on_change=print)


def _open_handles() -> int:
    count = DWORD()
    # -1 is this process
    windll.kernel32.GetProcessHandleCount(HANDLE(-1), byref(count))
    return count.value


def test_closed_folder_watches_leave_no_handles_open(tmp_path: Path, qapp: QGuiApplication):
    before = _open_handles()
    for _ in range(100):
        watcher.FolderWatch(tmp_path, recursive=True, on_change=print).close()
    # Each watch opens two, so a leak would show as 200
    assert _open_handles() - before < 10


def test_the_config_watcher_watches_named_folders_outside_without_their_subfolders(
    tmp_path: Path, qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch
):
    config, outside = tmp_path / "config", tmp_path / "outside"
    nested = outside / "nested"
    (config / "themes").mkdir(parents=True)
    (nested / "old").mkdir(parents=True)
    monkeypatch.setattr(watcher, "get_config_dir", lambda: str(config))
    monkeypatch.setattr(watcher, "get_config_path", lambda: str(config / "config.yaml"))
    qml_changed = _Signal()

    def uses_file(_path: str) -> bool:
        return True

    def qml_folders() -> set[Path]:
        return {config / "themes", outside, nested, tmp_path / "missing"}

    manager = SimpleNamespace(
        qml_changed=qml_changed, config_modified=_Signal(), uses_file=uses_file, qml_folders=qml_folders
    )
    config_watcher = watcher.ConfigWatcher(cast(Any, manager))
    try:
        files = [config / "themes" / "Dark.qml", outside / "Bar.qml", nested / "Light.qml"]
        # Before the others, so it would come first if it were reported
        (nested / "old" / "Old.qml").write_text("")
        for file in files:
            file.write_text("")
        _wait_for(lambda: all((str(file),) in qml_changed.calls for file in files))
        assert sorted(qml_changed.calls) == sorted((str(file),) for file in files)
    finally:
        config_watcher.stop()


def test_the_config_watcher_follows_a_config_that_names_another_outside_folder(
    tmp_path: Path, qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch
):
    config, old, new = tmp_path / "config", tmp_path / "old", tmp_path / "new"
    for folder in (config, old, new):
        folder.mkdir()
    monkeypatch.setattr(watcher, "get_config_dir", lambda: str(config))
    monkeypatch.setattr(watcher, "get_config_path", lambda: str(config / "config.yaml"))
    named = {old}
    qml_changed, config_modified = _Signal(), _Signal()

    def uses_file(_path: str) -> bool:
        return True

    def qml_folders() -> set[Path]:
        return set(named)

    manager = SimpleNamespace(
        qml_changed=qml_changed, config_modified=config_modified, uses_file=uses_file, qml_folders=qml_folders
    )
    config_watcher = watcher.ConfigWatcher(cast(Any, manager))
    try:
        # config.yaml now points to a theme in another folder
        named.remove(old)
        named.add(new)
        config_modified.emit()
        (old / "Old.qml").write_text("")
        (new / "New.qml").write_text("")
        _wait_for(lambda: (str(new / "New.qml"),) in qml_changed.calls)
        assert qml_changed.calls == [(str(new / "New.qml"),)]
    finally:
        config_watcher.stop()


def test_a_new_folder_is_looked_through(tmp_path: Path, monkeypatch: pytest.MonkeyPatch):
    monkeypatch.setattr(widget_files, "USER_WIDGETS_DIR", tmp_path / "widgets")
    handler, qml_changed, _ = _handler()
    folder = tmp_path / "widgets" / "Late"
    folder.mkdir(parents=True)
    (folder / "Late.qml").write_text("Text {}\n")
    (folder / "notes.txt").write_text("")
    handler.file_changed(str(tmp_path / "widgets"))
    assert qml_changed.calls == [(str(folder / "Late.qml"),)]


def test_a_folder_is_looked_through_only_for_the_files_yasb_uses(tmp_path: Path, monkeypatch: pytest.MonkeyPatch):
    config, outside = tmp_path / "config", tmp_path / "outside"
    clock = config / "widgets" / "Clock" / "Clock.qml"
    dark, bright = config / "themes" / "Dark.qml", outside / "Bright.qml"
    unrelated = [config / "temp" / f"Old{i}.qml" for i in range(50)] + [outside / f"Other{i}.qml" for i in range(50)]
    for file in [clock, dark, bright, *unrelated]:
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_text("Text {}\n")
    monkeypatch.setattr(widget_files, "USER_WIDGETS_DIR", config / "widgets")
    monkeypatch.setattr(watcher, "get_config_path", lambda: str(config / "config.yaml"))
    # uses_file says yes to everything, so any file we look at gets reported
    handler, qml_changed, config_modified = _handler(named_files={dark, bright})
    (config / "config.yaml").write_text("bars: {}\n")

    # Like too many changes at once in the config folder
    handler.file_changed(str(config))
    assert sorted(qml_changed.calls) == [(str(dark),), (str(clock),)]
    assert config_modified.calls == [()]

    qml_changed.calls.clear()
    handler.file_changed(str(outside))
    assert qml_changed.calls == [(str(bright),)]
