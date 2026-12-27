import logging
import os
from contextlib import suppress
from pathlib import Path

from PyQt6.QtCore import QCoreApplication, QEvent, QObject, QRect, QTimer, QUrl, pyqtSignal, pyqtSlot
from PyQt6.QtGui import QGuiApplication, QScreen
from PyQt6.QtQml import QQmlComponent, QQmlEngine

from core import theme_files, widget_files
from core.app.controller import reload_application
from core.app.windows.alert_dialog import show_alert
from core.bar.hotkeys import WidgetHotkeys
from core.bar.revisions import Revisions, path_key
from core.bar.window import BAR_QML, BarWindow
from core.config import get_config
from core.utils.win32.bindings.kernel32 import GetCurrentProcess, GetLastError, SetProcessWorkingSetSizeEx
from core.utils.win32.utils import display_monitors
from core.validation.config import YasbConfig

QML_RELOAD_DELAY_MS = 200
# Lets the screens settle after they wake up
MONITOR_CHECK_DELAY_MS = 500
# Lets the bars and widgets settle after they're built, so only what they no longer touch leaves RAM
PAGE_OUT_DELAY_MS = 5000


class BarManager(QObject):
    config_modified = pyqtSignal()
    qml_changed = pyqtSignal(str)

    def __init__(self, config: YasbConfig, engine: QQmlEngine):
        super().__init__()
        self.config = config
        self.bars: list[BarWindow] = []
        self.revisions = Revisions()
        self.engine = engine
        self.hotkeys = WidgetHotkeys(self)

        self._changed_qml: set[str] = set()
        self._qml_timer = QTimer(self)
        self._qml_timer.setSingleShot(True)
        self._qml_timer.setInterval(QML_RELOAD_DELAY_MS)
        self._qml_timer.timeout.connect(self._reload_changed_qml)
        self.qml_changed.connect(self._on_qml_changed)

        self._page_out_timer = QTimer(self)
        self._page_out_timer.setSingleShot(True)
        self._page_out_timer.setInterval(PAGE_OUT_DELAY_MS)
        self._page_out_timer.timeout.connect(_page_out_idle_memory)

        app = QGuiApplication.instance()
        if not isinstance(app, QGuiApplication):
            raise RuntimeError("BarManager requires a running QGuiApplication")
        self._app = app
        self._app.aboutToQuit.connect(self.shutdown)
        self._app.screenAdded.connect(self.on_screens_update)
        self._app.screenRemoved.connect(self.on_screens_update)
        self._app.primaryScreenChanged.connect(self._on_primary_screen_changed)
        self.config_modified.connect(self.on_config_modified)

        # Qt keeps a QScreen per display device, so when Windows hands the devices to other monitors,
        # QScreens only change geometry and keep the old monitor name
        self._monitors = display_monitors()
        self._monitor_timer = QTimer(self)
        self._monitor_timer.setSingleShot(True)
        self._monitor_timer.setInterval(MONITOR_CHECK_DELAY_MS)
        self._monitor_timer.timeout.connect(self._check_monitors)
        self._screens = self._app.screens()
        for screen in self._screens:
            screen.geometryChanged.connect(self._on_screen_geometry_changed)

    def _disconnect_reload_signals(self) -> None:
        self._monitor_timer.stop()
        for screen in self._screens:
            with suppress(TypeError, RuntimeError):
                screen.geometryChanged.disconnect(self._on_screen_geometry_changed)
        self._screens = []
        with suppress(TypeError):
            self._app.screenAdded.disconnect(self.on_screens_update)
            self._app.screenRemoved.disconnect(self.on_screens_update)
            self._app.primaryScreenChanged.disconnect(self._on_primary_screen_changed)
            self.config_modified.disconnect(self.on_config_modified)

    @pyqtSlot()
    def on_config_modified(self) -> None:
        try:
            config = get_config(show_error_dialog=True)
        except Exception as e:
            logging.error("Error loading config: %s", e)
            return
        if config is None or config == self.config:
            return
        logging.info("Configuration updated, reloading the bars.")
        keep_windows = _can_keep_windows(self.config, config)
        self.config = config
        if keep_windows:
            for bar in self.bars:
                if bar.config != config.bars[bar.name]:
                    bar.apply_config(config.bars[bar.name])
            self._finish_loading()
            return
        self.close_bars()
        # Qt keeps each folder's list of files, and refuses a layout or theme added since
        self.engine.clearComponentCache()
        self.initialize_bars()

    @pyqtSlot(QScreen)
    def on_screens_update(self, _screen: QScreen) -> None:
        logging.info("Screens updated. Re-initialising all bars.")
        self._disconnect_reload_signals()
        reload_application("Reloading Application because of screen update.")

    @pyqtSlot(QScreen)
    def _on_primary_screen_changed(self, screen: QScreen) -> None:
        if any(bar.enabled and "primary" in bar.screens for bar in self.config.bars.values()):
            self.on_screens_update(screen)

    @pyqtSlot(QRect)
    def _on_screen_geometry_changed(self, _geometry: QRect) -> None:
        self._monitor_timer.start()

    @staticmethod
    def _moved_monitors(before: dict[str, str], after: dict[str, str]) -> set[str]:
        """Track active display devices, omitting any newly connected or disconnected monitors."""
        devices = {monitor: device for device, monitor in after.items()}
        return {monitor for device, monitor in before.items() if devices.get(monitor, device) != device}

    def _check_monitors(self) -> None:
        moved = self._moved_monitors(self._monitors, display_monitors())
        if not moved:
            return
        logging.info("Monitors changed display devices, re-initialising all bars: %s", ", ".join(sorted(moved)))
        self._disconnect_reload_signals()
        reload_application("Reloading Application because monitors changed display devices.")

    @pyqtSlot(str)
    def _on_qml_changed(self, path: str) -> None:
        if not self.uses_file(path):
            return
        self._changed_qml.add(path)
        self._qml_timer.start()

    def named_files(self) -> set[Path]:
        """The layouts and themes config.yaml names, where they are or would be."""
        files = {bar.bar_file for bar in self.bars if bar.bar_file != BAR_QML}
        for bar in self.bars:
            theme = bar.config.theme
            if theme and theme.lower() != theme_files.DEFAULT_THEME:
                files.add(theme_files.config_qml_file(theme, theme_files.USER_THEMES_DIR))
        return files

    def uses_file(self, path: str) -> bool:
        """Whether a QML file is one the bars load: in the widgets folder, or a layout or theme config.yaml names.
        Any other QML file in the config folder is left alone."""
        key = path_key(path)
        return key.startswith(path_key(widget_files.USER_WIDGETS_DIR) + os.sep) or key in {
            path_key(file) for file in self.named_files()
        }

    def _compile_errors(self, url: QUrl) -> list[str]:
        component = QQmlComponent(self.engine, url)
        return [error.toString() for error in component.errors()] if component.isError() else []

    def _reload_changed_qml(self) -> None:
        paths = [Path(path) for path in self._changed_qml]
        self._changed_qml.clear()
        changed: set[str] = set()
        failed: list[str] = []
        for path in paths:
            if not path.is_file():
                self.revisions.bump(path)
            elif errors := self._compile_errors(self.revisions.next_url(path)):
                logging.error("%s has errors, bars keep the current version: %s", path, "; ".join(errors))
                failed.extend(errors)
                continue
            else:
                self.revisions.accept(path)
            changed.add(path_key(path))
        rebuilt = False
        for bar in self.bars:
            if (bar.uses(changed) or bar.widget_files_changed()) and bar.reload_qml(changed):
                rebuilt = True
        # The hotkeys belong to the widgets, which only a rebuilt bar replaces
        if rebuilt:
            self.hotkeys.restart(self.bars)
            self._page_out_timer.start()
        if failed:
            show_alert(
                title="A QML file has errors",
                message="The bars keep the version they show now. Fix the file and save it again.",
                details="\n".join(failed),
            )

    def _report_widget_errors(self) -> None:
        paths = {
            file.path
            for bar in self.bars
            for files in widget_files.bar_widget_files(bar.config).values()
            for file in files
        }
        errors = [error for path in sorted(paths) for error in self._compile_errors(self.revisions.url(path))]
        if errors:
            details = "\n".join(errors)
            logging.error("Some widgets have errors and were left out of the bars:\n%s", details)
            show_alert(
                title="Some widgets could not load",
                message="Their QML files have errors, so the bars show them without these widgets.",
                details=details,
            )

    def _report_missing_slots(self) -> None:
        missing: dict[str, str] = {}
        for bar in self.bars:
            # A layout that failed to load has its own alert
            if bar.item is None or bar.shown_file != bar.bar_file:
                continue
            slots: list[str] = sorted(bar.item.property("slotNames"))
            for slot, names in bar.config.widgets.items():
                if names and slot not in slots:
                    missing[f'"{slot}" in bar "{bar.name}"'] = f"its layout has {', '.join(slots) or 'no slots'}"
        if missing:
            show_alert(
                title="Some widgets aren't shown",
                message="They are in slots that the bar's layout doesn't have.",
                details="\n".join(f" - {slot}: {reason}" for slot, reason in missing.items()),
            )

    def qml_folders(self) -> set[Path]:
        return {file.parent for file in self.named_files()}

    def _find_screen(self, name: str) -> QScreen | None:
        primary = QGuiApplication.primaryScreen()
        wanted = primary.name() if name == "primary" and primary is not None else name
        screen = next((screen for screen in QGuiApplication.screens() if screen.name() == wanted), None)
        if screen is None:
            logging.warning("Screen '%s' from config not found among connected screens.", wanted)
        return screen

    def initialize_bars(self) -> None:
        bars = {name: bar for name, bar in self.config.bars.items() if bar.enabled}
        screens = QGuiApplication.screens()
        explicit = {
            name: [screen for screen_name in bar.screens if (screen := self._find_screen(screen_name)) is not None]
            for name, bar in bars.items()
            if bar.screens not in (["*"], ["**"])
        }
        assigned = {screen.name() for targets in explicit.values() for screen in targets}

        for name, bar in bars.items():
            if bar.screens == ["*"]:
                targets = [screen for screen in screens if screen.name() not in assigned]
            elif bar.screens == ["**"]:
                targets = screens
            else:
                targets = explicit[name]
            for screen in targets:
                self.bars.append(BarWindow(self.engine, name, screen, bar, self.revisions))
        self._finish_loading()

    def _finish_loading(self) -> None:
        widget_files.report_undefined_widgets(self.config)
        widget_files.report_outdated_widgets(self.config)
        self._report_widget_errors()
        self._report_missing_slots()
        self.hotkeys.restart(self.bars)
        self._page_out_timer.start()

    @pyqtSlot()
    def shutdown(self) -> None:
        self._disconnect_reload_signals()
        self._qml_timer.stop()
        self._page_out_timer.stop()
        self.close_bars()

    def close_bars(self) -> None:
        self.hotkeys.stop()
        for bar in self.bars:
            bar.close()
        self.bars.clear()
        # The bars' QML items must be deleted while their engine still exists
        QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete.value)


def _can_keep_windows(old: YasbConfig, new: YasbConfig) -> bool:
    live = {"bars": {"__all__": {"edge", "align", "length", "thickness", "margin", "animation", "widgets"}}}
    return old.model_dump(exclude=live) == new.model_dump(exclude=live)


def _page_out_idle_memory() -> None:
    if not SetProcessWorkingSetSizeEx(GetCurrentProcess(), -1, -1, 0):
        logging.warning("Failed to page out idle memory: error %d", GetLastError())
