"""Reads and changes config.yaml for the Settings window."""

import copy
import logging
from collections.abc import Callable
from functools import partial
from pathlib import Path
from typing import Any, cast

import yaml
from pydantic import ValidationError
from PyQt6.QtCore import QFileSystemWatcher, QObject, pyqtSignal, pyqtSlot
from PyQt6.QtGui import QGuiApplication

from core.config import get_config_path, parse_env
from core.settings.choices import copy_layout, describe_widgets, layout_choices, theme_choices, user_widgets
from core.setup import CONFIG_HEADER, ConfigDumper
from core.theme_files import DEFAULT_THEME
from core.utils.qml import qml_property
from core.utils.shell_utils import shell_open
from core.utils.validation_errors import format_pydantic_errors_to_yaml
from core.utils.win32.composition import host_backdrop_supported
from core.validation.bar import BarConfig
from core.validation.config import YasbConfig
from core.widget_files import builtin_manifests
from settings import SCRIPT_PATH

type Change = Callable[[dict[str, Any]], object]


def _validate(config: dict[str, Any]) -> YasbConfig:
    return YasbConfig(**parse_env(config))


def _parse(text: str) -> tuple[dict[str, Any], YasbConfig]:
    config: Any = yaml.safe_load(text) or {}
    if not isinstance(config, dict):
        raise ValueError("The file has no settings.")
    data = cast(dict[str, Any], config)
    model = _validate(data)
    if not model.bars:
        raise ValueError("The file has no bars.")
    return data, model


def _bar_options(config: dict[str, Any], name: str) -> dict[str, Any]:
    return config.setdefault("bars", {}).setdefault(name, {})


def _add_current(choices: list[dict[str, str]], current: str | None) -> tuple[list[dict[str, str]], str]:
    if current is None or current.casefold() == DEFAULT_THEME:
        current = ""
    for choice in choices:
        if choice["value"].casefold() == current.casefold():
            return choices, choice["value"]
    return [*choices, {"value": current, "text": current or "Default"}], current


class ConfigEditor(QObject):
    changed = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._path = Path(get_config_path())
        self._text: str | None = None
        self._config: dict[str, Any] = {}
        self._model: YasbConfig | None = None
        self._bar_name = ""
        self._problem = ""
        self._problem_details = ""
        self._save_problem = ""
        self._yasb_layouts = layout_choices()
        self._watcher = QFileSystemWatcher(self)
        self._watcher.fileChanged.connect(self.refresh)
        self._watcher.directoryChanged.connect(self.refresh)
        self._load()
        self._update_choices()

    def _update_choices(self) -> None:
        shown = [name for names in self._bar_config.widgets.values() for name in names]
        self._all_widgets = [*builtin_manifests(), *user_widgets()]
        self._manifests = describe_widgets(dict.fromkeys([*self._all_widgets, *shown]))
        self._themes, self._theme = _add_current(theme_choices(), self._bar_config.theme)
        self._layouts, self._layout = _add_current(self._yasb_layouts, self._bar_config.layout)

    def _file_unchanged(self) -> bool:
        try:
            return self._path.read_text(encoding="utf-8") == self._text
        except OSError, ValueError:
            return False

    def _load(self) -> None:
        # A replaced file is no longer watched
        self._watcher.addPaths([str(self._path.parent), str(self._path)])
        if self._model is not None and self._file_unchanged():
            return
        self._text, self._config, self._model = None, {}, None
        self._problem, self._problem_details = "config.yaml has an error", ""
        try:
            self._text = self._path.read_text(encoding="utf-8")
            self._config, self._model = _parse(self._text)
        except FileNotFoundError:
            self._problem = "config.yaml not found"
            self._problem_details = "Start YASB to create it."
        except ValidationError as e:
            self._problem_details = format_pydantic_errors_to_yaml(e)
        except (OSError, ValueError, TypeError, yaml.YAMLError) as e:
            self._problem_details = str(e)
        else:
            self._problem = ""
            if self._bar_name not in self._model.bars:
                self._bar_name = next(iter(self._model.bars))

    @pyqtSlot()
    def refresh(self) -> None:
        before = self._shown()
        self._load()
        self._update_choices()
        if self._shown() != before:
            self.changed.emit()

    def _shown(self) -> tuple[object, ...]:
        return self._text, self._problem_details, self._manifests, self._themes

    def _change(self, change: Change) -> None:
        self._save_problem = ""
        try:
            self._save(change)
        except ValidationError as e:
            self._save_problem = format_pydantic_errors_to_yaml(e)
        except OSError as e:
            self._save_problem = str(e)
        if self._save_problem:
            logging.error("Could not save %s: %s", self._path, self._save_problem)
        self._update_choices()
        self.changed.emit()

    def _save(self, change: Change) -> None:
        shown = self._config
        self._load()
        # The file changed since the click
        if self._model is None or self._config != shown:
            return
        new = copy.deepcopy(self._config)
        change(new)
        if new == self._config:
            return
        _validate(new)
        self._write(new)
        self._load()

    def _write(self, config: dict[str, Any]) -> None:
        # New options go above the widgets
        for bar in config["bars"].values():
            if "widgets" in bar:
                bar["widgets"] = bar.pop("widgets")
        text = yaml.dump(config, Dumper=ConfigDumper, sort_keys=False, allow_unicode=True)
        # Truncated last, YASB must never read an empty file
        with self._path.open("r+", encoding="utf-8") as file:
            file.write(CONFIG_HEADER + text)
            file.truncate()

    @property
    def _bar_config(self) -> BarConfig:
        return self._model.bars[self._bar_name] if self._model is not None else BarConfig()

    @qml_property(str, notify=changed)
    def problem(self) -> str:
        return self._problem

    @qml_property(str, notify=changed)
    def problemDetails(self) -> str:
        return self._problem_details

    @qml_property(str, notify=changed)
    def saveProblem(self) -> str:
        return self._save_problem

    @qml_property("QStringList", notify=changed)
    def bars(self) -> list[str]:
        return list(self._model.bars) if self._model is not None else []

    @qml_property(str, notify=changed)
    def bar(self) -> str:
        return self._bar_name

    @qml_property("QVariantMap", notify=changed)
    def options(self) -> dict[str, Any]:
        bar = self._bar_config
        return {**bar.model_dump(exclude={"widgets", "theme", "layout", "screens"}), "vertical": bar.vertical}

    @qml_property(int, notify=changed)
    def edgeLength(self) -> int:
        screens = [screen for screen in QGuiApplication.screens() if screen.name() in self._bar_config.screens]
        screen = screens[0] if screens else QGuiApplication.primaryScreen()
        if screen is None:
            return 0
        return screen.geometry().height() if self._bar_config.vertical else screen.geometry().width()

    @qml_property("QVariantList", notify=changed)
    def slots(self) -> list[dict[str, Any]]:
        return [{"name": slot, "widgets": names} for slot, names in self._bar_config.widgets.items()]

    @qml_property("QStringList", notify=changed)
    def allWidgets(self) -> list[str]:
        return self._all_widgets

    @qml_property("QVariantMap", notify=changed)
    def manifests(self) -> dict[str, dict[str, str]]:
        return self._manifests

    @qml_property("QVariantList", notify=changed)
    def screenChoices(self) -> list[dict[str, str]]:
        others = [bar.screens for name, bar in (self._model.bars if self._model else {}).items() if name != self.bar]
        everywhere = [{"value": "*", "text": "All screens"}]
        if self.screens == "**" or any(screens not in (["*"], ["**"]) for screens in others):
            everywhere = [{"value": "**", "text": "All screens"}, {"value": "*", "text": "All other screens"}]
        connected = dict.fromkeys(screen.name() for screen in QGuiApplication.screens())
        choices = [
            *everywhere,
            {"value": "primary", "text": "Primary screen"},
            *({"value": name, "text": name} for name in connected),
        ]
        return _add_current(choices, self.screens)[0]

    @qml_property(str, notify=changed)
    def screens(self) -> str:
        return ", ".join(self._bar_config.screens)

    @qml_property("QVariantList", notify=changed)
    def themeChoices(self) -> list[dict[str, str]]:
        return self._themes

    @qml_property(str, notify=changed)
    def theme(self) -> str:
        return self._theme

    @qml_property("QVariantList", notify=changed)
    def layoutChoices(self) -> list[dict[str, str]]:
        return self._layouts

    @qml_property(str, notify=changed)
    def layout(self) -> str:
        return self._layout

    @qml_property(bool, notify=changed)
    def customLayout(self) -> bool:
        return self._layout not in ("", *(choice["value"] for choice in self._yasb_layouts))

    @qml_property(bool, constant=True)
    def backdropSupported(self) -> bool:
        return host_backdrop_supported()

    @pyqtSlot(str)
    def selectBar(self, name: str) -> None:
        if self._model is None or name not in self._model.bars:
            return
        self._bar_name = name
        self._update_choices()
        self.changed.emit()

    @pyqtSlot(str, "QVariant")
    def setOption(self, key: str, value: object) -> None:
        if key == "edge":
            self._change(partial(self._set_edge, str(value)))
        elif key == "screens":
            self._change(partial(self._set, key, [value]))
        elif key == "theme":
            self._change(partial(self._set_theme, str(value)))
        elif key == "layout":
            self._change(partial(self._set_layout, str(value)))
        elif key == "auto_hide":
            self._change(partial(self._set_auto_hide, str(value)))
        else:
            self._change(partial(self._set, key, value))

    def _set(self, key: str, value: object, config: dict[str, Any]) -> None:
        bar = _bar_options(config, self._bar_name)
        if value == "":
            bar.pop(key, None)
        else:
            bar[key] = value

    def _set_layout(self, layout: str, config: dict[str, Any]) -> None:
        copy_layout(layout)
        self._set("layout", layout, config)

    def _set_theme(self, theme: str, config: dict[str, Any]) -> None:
        # An unset theme means the one at the top of the file
        self._set("theme", DEFAULT_THEME if not theme and config.get("theme") else theme, config)

    def _set_auto_hide(self, when: str, config: dict[str, Any]) -> None:
        self._set("auto_hide", when, config)
        if when != "never" and self._bar_config.reserve_space:
            self._set("reserve_space", False, config)

    def _set_edge(self, edge: str, config: dict[str, Any]) -> None:
        bar = _bar_options(config, self._bar_name)
        bar["edge"] = edge
        if BarConfig.model_validate({"edge": edge}).vertical != self._bar_config.vertical:
            bar.pop("align", None)

    @pyqtSlot(str, str, "QVariant")
    def setPart(self, key: str, part: str, value: object) -> None:
        self._change(partial(self._set_part, key, part, value))

    def _set_part(self, key: str, part: str, value: object, config: dict[str, Any]) -> None:
        _bar_options(config, self._bar_name).setdefault(key, {})[part] = value

    @pyqtSlot("QVariantMap")
    def setWidgets(self, widgets: dict[str, list[str]]) -> None:
        self._change(partial(self._set_widgets, widgets))

    def _set_widgets(self, widgets: dict[str, list[str]], config: dict[str, Any]) -> None:
        now: dict[str, list[str]] = _bar_options(config, self._bar_name)["widgets"]
        # Keeps names written as $env:NAME
        written = {parse_env(name): name for names in now.values() for name in names}
        for slot, names in widgets.items():
            now[slot] = [written.get(name, name) for name in names]

    @pyqtSlot(str)
    def newBar(self, name: str) -> None:
        self._change(partial(self._add_bar, name))
        self.selectBar(name)

    def _add_bar(self, name: str, config: dict[str, Any]) -> None:
        bar = copy.deepcopy(_bar_options(config, self._bar_name))
        bar["widgets"] = {slot: [] for slot in self._bar_config.widgets}
        # Two bars on one edge would overlap
        bar["edge"] = "bottom" if self._bar_config.edge == "top" else "top"
        bar.pop("enabled", None)
        if self._bar_config.vertical:
            bar.pop("align", None)
        config["bars"][name] = bar

    @pyqtSlot(str)
    def renameBar(self, name: str) -> None:
        self._change(partial(self._rename_bar, self._bar_name, name))
        self.selectBar(name)

    def _rename_bar(self, old: str, name: str, config: dict[str, Any]) -> None:
        bars: dict[str, Any] = config.get("bars") or {old: {}}
        config["bars"] = {name if key == old else key: bar for key, bar in bars.items()}

    @pyqtSlot()
    def deleteBar(self) -> None:
        self._change(partial(self._delete_bar, self._bar_name))

    def _delete_bar(self, name: str, config: dict[str, Any]) -> None:
        del config["bars"][name]

    @pyqtSlot()
    def openConfig(self) -> None:
        shell_open(str(self._path if self._path.exists() else self._path.parent))

    @pyqtSlot(str, result="bool")
    def isInstalled(self, program: str) -> bool:
        return Path(SCRIPT_PATH, program).exists()

    @pyqtSlot(str)
    def openProgram(self, program: str) -> None:
        shell_open(str(Path(SCRIPT_PATH, program)))
