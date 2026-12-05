import shutil
from collections.abc import Iterator
from pathlib import Path

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QByteArray, QObject, QUrl
from PyQt6.QtGui import QColor, QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine

from core.qml_types import register_qml_types
from core.widget_files import BUILTIN_WIDGETS_DIR
from settings import QML_IMPORT_PATH

# A widget, one of its colour settings, and the theme colour that setting takes while the widget file leaves it unset
COLORS = [
    ("Github", "badgeColor", "colors.critical"),
    ("Github", "unreadColor", "colors.accent"),
    ("Github", "errorColor", "colors.critical"),
    ("Gpu", "temperatureColor", "colors.warning"),
    ("Media", "activeColor", "colors.success"),
    ("NetworkTraffic", "tabBorderColor", "colors.cardBorder"),
    ("NetworkTraffic", "detailColor", "menu.background"),
    ("NetworkTraffic", "detailBorderColor", "menu.border"),
    ("Notifications", "badgeColor", "colors.critical"),
    ("Obs", "liveColor", "colors.critical"),
    ("Obs", "pausedColor", "colors.warning"),
    ("Obs", "strongTextColor", "colors.textOnAccent"),
    ("Taskbar", "countColor", "colors.border"),
]


@pytest.fixture
def engine(qapp: QGuiApplication) -> Iterator[QQmlEngine]:
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    yield engine
    sip.delete(engine)


def _unbound_copy(widget: str, folder: Path) -> Path:
    """A copy of a widget's file whose Settings can be made here. The real file binds its inline components to
    itself, and making the whole widget instead would start the services behind it."""
    # The whole folder, for a widget whose file uses others beside it
    shutil.copytree(BUILTIN_WIDGETS_DIR / widget, folder, dirs_exist_ok=True)
    path = folder / f"{widget}.qml"
    source = path.read_text(encoding="utf-8")
    pragma = "pragma ComponentBehavior: Bound"
    assert pragma in source
    path.write_text(source.replace(pragma, ""), encoding="utf-8")
    return path


def _settings_and_theme(widget: str, engine: QQmlEngine, folder: Path) -> QObject:
    """An object holding a theme and the settings of a widget that takes its colours from it."""
    path = _unbound_copy(widget, folder)
    source = f"""
import QtQuick
import Yasb.Themes

QtObject {{
    id: root
    readonly property Theme theme: Theme {{}}
    readonly property QtObject settings: {widget}.Settings {{ theme: root.theme }}
}}
"""
    component = QQmlComponent(engine)
    component.setData(QByteArray(source.encode()), QUrl.fromLocalFile(str(path.with_name("test.qml"))))
    root = component.create()
    assert isinstance(root, QObject), [error.toString() for error in component.errors()]
    return root


def _set_theme_color(root: QObject, theme_color: str, value: str) -> None:
    theme: QObject = root.property("theme")
    group, name = theme_color.split(".")
    theme.property(group).setProperty(name, QColor(value))


@pytest.mark.parametrize(("widget", "setting", "theme_color"), COLORS)
def test_a_widget_color_follows_the_theme(
    widget: str, setting: str, theme_color: str, engine: QQmlEngine, tmp_path: Path
):
    root = _settings_and_theme(widget, engine, tmp_path)
    _set_theme_color(root, theme_color, "#123456")
    assert root.property("settings").property(setting) == QColor("#123456")
    sip.delete(root)


def test_the_chosen_period_tab_is_the_selected_fill_over_a_card(engine: QQmlEngine, tmp_path: Path):
    root = _settings_and_theme("NetworkTraffic", engine, tmp_path)
    _set_theme_color(root, "colors.card", "#123456")
    _set_theme_color(root, "colors.selected", "transparent")
    assert root.property("settings").property("tabColor") == QColor("#123456")
    _set_theme_color(root, "colors.selected", "#654321")
    assert root.property("settings").property("tabColor") == QColor("#654321")
    sip.delete(root)
