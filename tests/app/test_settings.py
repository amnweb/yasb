# pyright: reportPrivateUsage=false

from pathlib import Path
from types import SimpleNamespace
from typing import Any

import pytest
import yaml
from PyQt6.QtCore import QObject, QRect, QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine, QQmlExpression, qmlContext, qmlRegisterUncreatableType
from PyQt6.QtQuick import QQuickWindow

from core import widget_files
from core.settings import choices, config_editor
from core.settings.config_editor import ConfigEditor
from core.setup import CONFIG_HEADER
from core.widget_files import builtin_manifests
from settings import QML_IMPORT_PATH
from tests.support.qt import wait

CONFIG = f"""{CONFIG_HEADER}update_check: true
bars:
  main:
    edge: top
    length: 1200
    align: left
    screens:
      - primary
    widgets:
      left:
        - QuickLaunch
        - Clock
      right:
        - Volume
        - my.widget
"""


@pytest.fixture
def path(tmp_path: Path, monkeypatch: pytest.MonkeyPatch, qapp: QGuiApplication) -> Path:
    file = tmp_path / "config.yaml"
    file.write_text(CONFIG, encoding="utf-8")
    monkeypatch.setattr(config_editor, "get_config_path", lambda: str(file))
    monkeypatch.setattr(choices, "USER_WIDGETS_DIR", tmp_path / "widgets")
    monkeypatch.setattr(choices, "USER_LAYOUTS_DIR", tmp_path / "layouts")
    monkeypatch.setattr(choices, "USER_THEMES_DIR", tmp_path / "themes")
    return file


def _bars(path: Path) -> dict[str, Any]:
    return yaml.safe_load(path.read_text(encoding="utf-8"))["bars"]


def test_the_options_show_the_defaults_and_save_only_the_change(path: Path):
    editor = ConfigEditor()
    options = editor.property("options")
    assert (options["length"], options["thickness"], options["vertical"]) == (1200, 40, False)
    editor.setOption("thickness", 32)
    editor.setPart("margin", "top", 4)
    expected = yaml.safe_load(CONFIG)
    expected["bars"]["main"] |= {"thickness": 32, "margin": {"top": 4}}
    assert yaml.safe_load(path.read_text(encoding="utf-8")) == expected


def test_new_options_go_above_the_widgets(path: Path):
    path.write_text(CONFIG + "    auto_hide: always\n", encoding="utf-8")
    editor = ConfigEditor()
    editor.setOption("thickness", 32)
    options = ["edge", "length", "align", "screens", "auto_hide", "thickness", "widgets"]
    assert list(_bars(path)["main"]) == options


def test_another_edge_keeps_the_slots_and_only_an_alignment_it_has(path: Path):
    editor = ConfigEditor()
    before = _bars(path)["main"]
    editor.setOption("edge", "bottom")
    assert _bars(path)["main"] == {**before, "edge": "bottom"}
    editor.setOption("edge", "right")
    del before["align"]
    assert _bars(path)["main"] == {**before, "edge": "right"}
    editor.setOption("align", "top")
    editor.newBar("second")
    assert _bars(path)["second"]["edge"] == "top" and "align" not in _bars(path)["second"]


def _screen(name: str, width: int, height: int) -> SimpleNamespace:
    return SimpleNamespace(name=lambda: name, geometry=lambda: QRect(0, 0, width, height))


def test_the_length_is_measured_on_the_bars_own_screen(path: Path, monkeypatch: pytest.MonkeyPatch):
    big, small = _screen("BIG", 2560, 1440), _screen("SMALL", 1280, 720)
    monkeypatch.setattr(
        config_editor, "QGuiApplication", SimpleNamespace(screens=lambda: [big, small], primaryScreen=lambda: big)
    )
    editor = ConfigEditor()
    assert editor.property("edgeLength") == 2560
    editor.setOption("screens", "SMALL")
    assert editor.property("edgeLength") == 1280
    editor.setOption("edge", "left")
    assert editor.property("edgeLength") == 720


def test_a_bar_that_hides_reserves_no_space(path: Path):
    editor = ConfigEditor()
    for when in ("always", "maximized"):
        editor.setOption("auto_hide", "never")
        editor.setOption("reserve_space", True)
        editor.setOption("auto_hide", when)
        assert (_bars(path)["main"]["auto_hide"], _bars(path)["main"]["reserve_space"]) == (when, False)


def test_yasbs_layouts_can_be_picked(path: Path):
    folder = path.parent / "layouts"
    folder.mkdir()
    (folder / "islands.qml").write_text("mine", encoding="utf-8")
    editor = ConfigEditor()
    assert [choice["text"] for choice in editor.property("layoutChoices")] == ["bar", "floating", "islands", "Default"]
    editor.setOption("layout", "floating")
    assert _bars(path)["main"]["layout"] == "floating" and (folder / "floating.qml").is_file()
    assert [choice["text"] for choice in editor.property("layoutChoices")] == ["bar", "floating", "islands"]
    editor.setOption("layout", "islands")
    assert (folder / "islands.qml").read_text(encoding="utf-8") == "mine"
    assert not editor.property("customLayout")


def test_a_custom_layout_shows_its_name(path: Path):
    path.write_text(CONFIG.replace("    edge: top", "    layout: someone.pills\n    edge: top"), encoding="utf-8")
    editor = ConfigEditor()
    assert editor.property("customLayout")
    assert editor.property("layoutChoices")[-1] == {"value": "someone.pills", "text": "someone.pills"}
    assert editor.property("layout") == "someone.pills"


def test_a_layout_that_cant_be_copied_isnt_saved(path: Path):
    (path.parent / "layouts").touch()
    editor = ConfigEditor()
    editor.setOption("layout", "floating")
    assert editor.property("saveProblem") and path.read_text(encoding="utf-8") == CONFIG


def test_widgets_are_saved_only_when_they_change(path: Path):
    editor = ConfigEditor()
    editor.setWidgets({"left": ["QuickLaunch", "Clock"], "right": ["Volume", "my.widget"]})
    assert path.read_text(encoding="utf-8") == CONFIG
    editor.setWidgets({"left": ["QuickLaunch"], "right": ["Volume", "Clock", "Media"]})
    assert _bars(path)["main"]["widgets"] == {"left": ["QuickLaunch"], "right": ["Volume", "Clock", "Media"]}


def test_bars_are_made_renamed_and_deleted(path: Path):
    editor = ConfigEditor()
    editor.newBar("second")
    assert editor.property("bar") == "second"
    second = {"edge": "bottom", "length": 1200, "align": "left", "screens": ["primary"]}
    assert _bars(path)["second"] == {**second, "widgets": {"left": [], "right": []}}
    editor.renameBar("other")
    assert editor.property("bar") == "other" and list(_bars(path)) == ["main", "other"]
    editor.deleteBar()
    assert editor.property("bar") == "main"
    assert path.read_text(encoding="utf-8") == CONFIG


def test_a_file_changed_by_hand_is_never_overwritten(path: Path):
    editor = ConfigEditor()
    changed = CONFIG.replace("- Clock", "- Media")
    path.write_text(changed, encoding="utf-8")
    editor.setWidgets({"left": ["QuickLaunch"]})
    assert path.read_text(encoding="utf-8") == changed
    assert editor.property("slots")[0]["widgets"] == ["QuickLaunch", "Media"]
    editor.setWidgets({"left": ["QuickLaunch"]})
    assert _bars(path)["main"]["widgets"]["left"] == ["QuickLaunch"]


@pytest.mark.parametrize("text", ["bars: [", "bars:\n  main:\n    edge: up\n", "bars: {}\n", "- a\n", "1: 2\n"])
def test_a_broken_file_shows_why_and_is_not_touched(path: Path, text: str):
    path.write_text(text, encoding="utf-8")
    editor = ConfigEditor()
    assert editor.property("problem") and editor.property("problemDetails")
    editor.setOption("thickness", 32)
    assert path.read_text(encoding="utf-8") == text and editor.property("slots") == []


def test_a_value_yasb_would_refuse_is_not_saved(path: Path):
    editor = ConfigEditor()
    editor.setOption("thickness", -1)
    assert editor.property("saveProblem") and path.read_text(encoding="utf-8") == CONFIG
    editor.setOption("thickness", 30)
    assert editor.property("saveProblem") == ""


def test_a_copy_of_yasbs_widget_is_still_yasbs(path: Path, monkeypatch: pytest.MonkeyPatch):
    monkeypatch.setattr(widget_files, "USER_WIDGETS_DIR", path.parent / "widgets")
    for name in ("amnweb.taskbar", "Clock", "Mine"):
        file = widget_files.user_widget_file(name)
        file.parent.mkdir(parents=True)
        file.touch()
    manifest = '{"id": "amnweb.taskbar", "title": "Taskbar"}'
    widget_files.user_widget_file("amnweb.taskbar").with_name("manifest.json").write_text(manifest, encoding="utf-8")
    assert choices.user_widgets() == ["amnweb.taskbar", "Mine"]
    assert ConfigEditor().property("allWidgets") == [*builtin_manifests(), "amnweb.taskbar", "Mine"]
    found = choices.describe_widgets(["Clock", "Taskbar", "amnweb.taskbar", "Mine", "gone"])
    assert found["Clock"]["description"] == builtin_manifests()["Clock"]["description"]
    assert {name: data["title"] for name, data in found.items()} == {
        "Clock": "Clock",
        "Taskbar": "Taskbar",
        "amnweb.taskbar": "Taskbar (amnweb.taskbar)",
        "Mine": "Mine",
        "gone": "gone",
    }


def test_a_bar_shows_the_slots_in_the_file(path: Path):
    path.write_text(CONFIG.replace("right:", "end:"), encoding="utf-8")
    editor = ConfigEditor()
    assert [slot["name"] for slot in editor.property("slots")] == ["left", "end"]
    editor.newBar("second")
    assert editor.property("slots") == [{"name": "left", "widgets": []}, {"name": "end", "widgets": []}]


def test_a_widget_from_the_environment_stays_that_way(path: Path, monkeypatch: pytest.MonkeyPatch):
    monkeypatch.setenv("MY_WIDGET", "Clock")
    path.write_text(CONFIG.replace("- Clock", "- $env:MY_WIDGET"), encoding="utf-8")
    editor = ConfigEditor()
    assert editor.property("slots")[0] == {"name": "left", "widgets": ["QuickLaunch", "Clock"]}
    editor.setWidgets({"left": ["QuickLaunch"], "right": ["Volume", "Clock", "my.widget"]})
    assert _bars(path)["main"]["widgets"]["right"] == ["Volume", "$env:MY_WIDGET", "my.widget"]


def test_a_bar_shows_the_theme_it_uses(path: Path):
    themes = path.parent / "themes"
    (themes / "amnweb.nord").mkdir(parents=True)
    (themes / "amnweb.nord" / "Nord.qml").touch()
    (themes / "mine.qml").touch()
    editor = ConfigEditor()
    assert [choice["text"] for choice in editor.property("themeChoices")] == ["Default", "amnweb.nord", "mine"]
    editor.setOption("theme", "mine")
    assert _bars(path)["main"]["theme"] == "mine" and editor.property("theme") == "mine"
    editor.setOption("theme", "")
    assert path.read_text(encoding="utf-8") == CONFIG

    path.write_text(CONFIG.replace("bars:", "theme: mine\nbars:"), encoding="utf-8")
    editor.refresh()
    assert editor.property("theme") == "mine"
    editor.setOption("theme", "")
    assert _bars(path)["main"]["theme"] == "default" and editor.property("theme") == ""


def test_it_saves_while_a_program_reads_the_file(path: Path):
    editor = ConfigEditor()
    with path.open(encoding="utf-8"):
        editor.setOption("thickness", 32)
    assert _bars(path)["main"]["thickness"] == 32
    editor.setOption("thickness", "")
    assert path.read_text(encoding="utf-8") == CONFIG


def test_only_installed_programs_can_be_opened(path: Path, monkeypatch: pytest.MonkeyPatch):
    opened: list[str] = []
    addons = path.with_name("yasb_addons.exe")
    addons.touch()
    monkeypatch.setattr(config_editor, "SCRIPT_PATH", str(path.parent))
    monkeypatch.setattr(config_editor, "shell_open", opened.append)
    editor = ConfigEditor()
    assert editor.isInstalled("yasb_addons.exe") and not editor.isInstalled("yasb_cloud.exe")
    editor.openProgram("yasb_addons.exe")
    assert opened == [str(addons)]


def test_the_window_shows_the_bars_widgets_and_saves_whole_pixels(path: Path):
    qmlRegisterUncreatableType(ConfigEditor, "Yasb", 1, 0, "", "ConfigEditor")
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    component = QQmlComponent(
        engine, QUrl.fromLocalFile(str(Path(QML_IMPORT_PATH, "Yasb", "Settings", "SettingsWindow.qml")))
    )
    editor = ConfigEditor()
    window = component.createWithInitialProperties({"config": editor})
    assert isinstance(window, QQuickWindow), [error.toString() for error in component.errors()]
    editor.setParent(window)
    page = next(item for item in window.findChildren(QObject) if item.property("rows") is not None)
    names = "Array.from({ length: rows.count }, (_, index) => rows.get(index).name).join(' ')"
    shown, _ = QQmlExpression(qmlContext(page), page, names).evaluate()
    assert shown == "left QuickLaunch Clock right Volume my.widget"
    assert path.read_text(encoding="utf-8") == CONFIG
    editor.setOption("length", "50%")
    page = next(item for item in window.findChildren(QObject) if item.property("lengthKind") is not None)
    QQmlExpression(qmlContext(page), page, "config.setOption('length', convertLength('pixels'))").evaluate()
    length = _bars(path)["main"]["length"]
    assert type(length) is int and length == round(editor.property("edgeLength") / 2)
    window.deleteLater()
    wait(0)
