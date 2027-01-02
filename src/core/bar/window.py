from __future__ import annotations

import logging
import math
import os
import uuid
from datetime import datetime
from pathlib import Path
from typing import TYPE_CHECKING, override

from PyQt6.QtCore import (
    QCoreApplication,
    QEvent,
    QObject,
    QPointF,
    QRect,
    QRectF,
    QSizeF,
    Qt,
    QTimer,
    pyqtProperty,
    pyqtSignal,
    pyqtSlot,
)
from PyQt6.QtGui import QCloseEvent, QColor, QMouseEvent, QRegion, QScreen
from PyQt6.QtQml import QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem, QQuickWindow

from core.app.controller import exit_application, reload_application
from core.app.windows.alert_dialog import show_alert
from core.bar.animation import BarAnimationManager
from core.bar.appbar import AppBarManager
from core.bar.autohide import AutoHideManager
from core.bar.geometry import bar_geometry, bar_length
from core.bar.maximized import MaximizedWindows
from core.bar.revisions import Revisions, path_key
from core.events.service import EventService
from core.theme_files import config_qml_file, load_theme
from core.utils.environment import create_widget_service
from core.utils.qml import qml_property
from core.utils.win32 import app_bar
from core.utils.win32.bindings.user32 import MonitorFromWindow
from core.utils.win32.composition import BackdropWindow, host_backdrop_supported
from core.utils.win32.constants import MONITOR_DEFAULTTONEAREST
from core.widget_files import bar_widget_files
from settings import APP_BAR_TITLE, DEFAULT_CONFIG_DIRECTORY, SCRIPT_PATH

if TYPE_CHECKING:
    from core.validation.bar import BarConfig

BAR_QML = Path(SCRIPT_PATH) / "core" / "qml" / "Yasb" / "Bar" / "Bar.qml"
USER_LAYOUTS_DIR = Path(DEFAULT_CONFIG_DIRECTORY) / "layouts"
DEFAULT_LAYOUT = "default"
SCREENSHOT_DIR = Path.home() / "Pictures" / "YASB_Screenshots"
SCREENSHOT_MARGIN = 10
# Long enough for the menu that asked for a screenshot to leave the screen
SCREENSHOT_DELAY_MS = 200

APP_BAR_EDGES = {
    "top": app_bar.AppBarEdge.Top,
    "bottom": app_bar.AppBarEdge.Bottom,
    "left": app_bar.AppBarEdge.Left,
    "right": app_bar.AppBarEdge.Right,
}

# QRect.adjust() deltas, per unit of overhang, that grow the window away from its screen edge
OVERHANG_SIDES = {"top": (0, 0, 0, 1), "bottom": (0, -1, 0, 0), "left": (0, 0, 1, 0), "right": (-1, 0, 0, 0)}


class BarContext(QObject):
    autoHideChanged = pyqtSignal()
    themeChanged = pyqtSignal()

    def __init__(self, window: BarWindow):
        super().__init__(window)
        self._window = window
        files = bar_widget_files(window.config)
        self.widget_keys = {path_key(file.path) for slot_files in files.values() for file in slot_files}
        self._widgets = {
            slot: [{"name": file.name, "url": window.revisions.url(file.path).toString()} for file in slot_files]
            for slot, slot_files in files.items()
        }
        self._theme: QObject | None = None
        self.theme_keys: set[str] = set()
        self.update_theme()

    def update_theme(self) -> None:
        """Loads the bar's theme, and again after its file changed, in place of the one shown."""
        window, shown = self._window, self._theme
        self._theme, self.theme_keys, errors = load_theme(window.engine, window.revisions, window.config.theme, self)
        if errors:
            logging.error("Bar %s uses the default theme, its theme could not load: %s", window.name, errors[0])
            show_alert(
                title=f"Failed to load the theme of bar '{window.name}'",
                message="The bar uses the default theme instead.",
                details=errors[0],
            )
        if shown is not None:
            self.themeChanged.emit()
            shown.deleteLater()

    @qml_property(str, constant=True)
    def name(self) -> str:
        return self._window.name

    def _get_theme(self) -> QObject | None:
        return self._theme

    theme = pyqtProperty(QObject, _get_theme, notify=themeChanged)

    @qml_property(str, constant=True)
    def screenName(self) -> str:
        return self._window.target_screen.name()

    @qml_property(str, constant=True)
    def edge(self) -> str:
        return self._window.config.edge

    @qml_property("QVariantMap", constant=True)
    def widgets(self) -> dict[str, list[dict[str, str]]]:
        return self._widgets

    def _get_auto_hide(self) -> bool:
        return self._window.autohide_enabled

    def _set_auto_hide(self, enabled: bool) -> None:
        if enabled != self._window.autohide_enabled:
            if enabled:
                self._window.enable_autohide()
            else:
                self._window.disable_autohide()

    autoHide = pyqtProperty(bool, _get_auto_hide, _set_auto_hide, notify=autoHideChanged)

    @pyqtSlot()
    def screenshot(self) -> None:
        QTimer.singleShot(SCREENSHOT_DELAY_MS, self._window.save_screenshot)

    @pyqtSlot()
    def reload(self) -> None:
        reload_application("Reloading Application from the bar menu...")

    @pyqtSlot()
    def exit(self) -> None:
        exit_application("Exiting Application from the bar menu...")

    @pyqtSlot(str, QObject, result=QObject)
    def createService(self, name: str, parent: QObject | None = None) -> QObject | None:
        """Lazily instantiate a named widget service QObject for QML without consuming registration slots."""
        return create_widget_service(name, parent)

    @pyqtSlot(str, result="QString")
    def resolvePath(self, path: str) -> str:
        """Expand user home (~) and environment variables (%VAR%) in a path."""
        return os.path.expanduser(os.path.expandvars(path.strip()))


class BarWindow(QQuickWindow):
    cli_requested = pyqtSignal(str, str)
    # A mouse press on the bar, in window coordinates
    pressed = pyqtSignal(QPointF)

    def __init__(
        self,
        engine: QQmlEngine,
        name: str,
        screen: QScreen,
        config: BarConfig,
        revisions: Revisions | None = None,
    ):
        super().__init__()
        self.engine = engine
        # A child of the engine, so a trim still pending when the engine is deleted goes with it
        self._trim_timer = QTimer(engine)
        self._trim_timer.setSingleShot(True)
        self._trim_timer.timeout.connect(engine.trimComponentCache)
        self.revisions = revisions or Revisions()
        self.name = name
        self.config = config
        self.target_screen = screen
        self.bar_id = f"{name}_{screen.name().replace('\\', '').replace('.', '')}_{str(uuid.uuid4())[:8]}"
        self.hide_on_fullscreen = config.hide_on_fullscreen and config.always_on_top
        self.autohide_manager: AutoHideManager | None = None
        self.has_maximized_window = False
        self._maximized_windows = MaximizedWindows.instance()
        self._follows_maximized = False
        self._hide_when_maximized = config.auto_hide == "maximized" and not config.reserve_space
        self._had_autohide_before = False
        # Set by create(), which runs after the first layout loads
        # We need this to track maximized windows when YASB needs it.
        self.hwnd = 0
        self._app_bar = app_bar.Win32AppBar()
        self._event_service = EventService()
        self.item: QQuickItem | None = None
        self.context: BarContext | None = None
        self.shown_file: Path | None = None
        self.load_errors: list[str] = []
        self.overhang = 0
        self._backdrop_window: BackdropWindow | None = None
        self.bar_file = self._resolve_bar_file()

        flags = Qt.WindowType.Tool | Qt.WindowType.FramelessWindowHint
        if config.always_on_top:
            flags |= Qt.WindowType.WindowStaysOnTopHint
        self.setFlags(flags)
        self.setTitle(APP_BAR_TITLE)
        self.setScreen(screen)
        self.setColor(QColor(Qt.GlobalColor.transparent))
        self.widthChanged.connect(self._fit_item)
        self.heightChanged.connect(self._fit_item)
        self._load_bar()

        self.create()
        self.hwnd = int(self.winId())

        self.reposition()
        if config.backdrop and not host_backdrop_supported():
            logging.warning("Bar %s has no blur: its backdrop needs Windows 11", self.name)
        elif config.backdrop:
            try:
                self._backdrop_window = BackdropWindow(self)
                self._fit_backdrop()
            except OSError:
                logging.exception("Could not create the backdrop for bar %s", self.name)
        self._animation = BarAnimationManager(self, self)

        if self.hide_on_fullscreen or config.reserve_space:
            AppBarManager().register_bar(self.hwnd, self)
        self.update_app_bar()

        if config.auto_hide == "always":
            self.enable_autohide()
        self._on_maximized_changed()

        screen.geometryChanged.connect(self._on_screen_changed, Qt.ConnectionType.QueuedConnection)
        self.cli_requested.connect(self.handle_cli)
        self._event_service.register_event("handle_bar_cli", self.cli_requested)

        self._animation.show_bar(initial=True)

    def _resolve_bar_file(self) -> Path:
        """The bar's layout file, as config.yaml names it, or the built-in bar."""
        layout = self.config.layout
        if layout is None or layout.lower() == DEFAULT_LAYOUT:
            return BAR_QML
        return config_qml_file(layout, USER_LAYOUTS_DIR)

    def _create(self, path: Path) -> tuple[QQuickItem | None, BarContext | None, list[str]]:
        if not path.is_file():
            return None, None, [f"{path} does not exist"]
        context = BarContext(self)
        component = QQmlComponent(self.engine, self.revisions.url(path))
        created = None if component.isError() else component.createWithInitialProperties({"context": context})
        errors = [error.toString() for error in component.errors()]
        item = created if isinstance(created, QQuickItem) else None
        if not errors and (item is None or item.property("slotNames") is None):
            errors.append(f"{path} is not a bar, its root must be Bar or BarBase from 'import Yasb.Bar'")
        if item is None or errors:
            if created is not None:
                created.deleteLater()
            context.deleteLater()
            return None, None, errors
        return item, context, []

    def _show(self, item: QQuickItem, context: BarContext, path: Path) -> None:
        old_item, old_context = self.item, self.context
        self.item, self.context, self.shown_file = item, context, path
        item.setParentItem(self.contentItem())
        if self.config.length == "auto":
            (item.implicitHeightChanged if self.config.vertical else item.implicitWidthChanged).connect(self._fit_item)
        if item.property("edgeRadius") is not None:
            getattr(item, "edgeRadiusChanged").connect(self.reposition)
        getattr(item, "backdropShapesChanged").connect(self._fit_backdrop)
        getattr(item, "backdropPathChanged").connect(self._fit_backdrop)
        if old_item is not None:
            old_item.setParentItem(None)
            old_item.deleteLater()
        if old_context is not None:
            old_context.deleteLater()
        self._trim_timer.start()
        self._warn_about_missing_slots(path)
        self._follow_maximized()

    def _fit_item(self) -> None:
        if self.item is None:
            return
        edge, vertical, overhang = self.config.edge, self.config.vertical, self.overhang
        available = self.height() if vertical else self.width()
        length = available
        offset = 0
        if self._fits_content():
            length = max(0, min(self._content_length(), available))
            if self.config.align == "center":
                offset = (available - length) // 2
            elif self.config.align in ("right", "bottom"):
                offset = available - length
        if vertical:
            self.item.setX(overhang if edge == "right" else 0)
            self.item.setY(offset)
            self.item.setSize(QSizeF(max(0, self.width() - overhang), length))
        else:
            self.item.setX(offset)
            self.item.setY(overhang if edge == "bottom" else 0)
            self.item.setSize(QSizeF(length, max(0, self.height() - overhang)))
        self._fit_backdrop()
        if overhang:
            self._update_mask()

    def _fit_backdrop(self) -> None:
        item = self.item
        if self._backdrop_window is not None and item is not None:
            try:
                shapes = [
                    (QRectF(shape["x"], shape["y"], shape["width"], shape["height"]), float(shape["radius"]))
                    for shape in item.property("backdropShapes").toVariant()
                ]
            except AttributeError, KeyError, TypeError, ValueError:
                logging.warning("Bar %s has invalid backdropShapes, so it has no blur", self.name)
                shapes = []
            self._backdrop_window.set_shapes(
                QRectF(item.x(), item.y(), item.width(), item.height()),
                shapes,
                str(item.property("backdropPath") or ""),
            )

    def _load_bar(self) -> None:
        path = self.bar_file
        item, context, errors = self._create(path)
        if item is None and path != BAR_QML:
            details = "\n".join(errors)
            logging.error("Bar %s could not load %s, using the built-in bar:\n%s", self.name, path, details)
            show_alert(
                title=f"Failed to load the layout of bar '{self.name}'",
                message="YASB is showing its built-in bar instead.",
                details=details,
            )
            path = BAR_QML
            item, context, errors = self._create(path)
        self.load_errors = errors
        for error in errors:
            logging.error("Bar %s: %s", self.name, error)
        if item is not None and context is not None:
            self._show(item, context, path)

    def reload_qml(self, changed: set[str]) -> bool:
        """Builds the bar again after the files with keys *changed* did, and tells whether it did. When of its files
        only its theme changed, the theme is swapped in instead."""
        context = self.context
        if (
            context is not None
            and not changed & (context.widget_keys | {path_key(self.bar_file)})
            and not self.widget_files_changed()
        ):
            context.update_theme()
            self.reposition()
            logging.info("Bar %s reloaded its theme", self.name)
            return False
        return self.rebuild()

    def apply_config(self, config: BarConfig) -> None:
        old, self.config = self.config, config
        self.rebuild()
        if (old.edge, old.thickness, old.margin) != (config.edge, config.thickness, config.margin):
            self._on_screen_changed()

    def rebuild(self) -> bool:
        path = self.bar_file
        item, context, errors = self._create(path)
        if item is None and self.shown_file == BAR_QML and path != BAR_QML:
            path = BAR_QML
            item, context, _ = self._create(path)
        if item is None or context is None:
            details = "\n".join(errors)
            logging.error(
                "Bar %s kept its current content, %s could not be loaded:\n%s", self.name, self.bar_file, details
            )
            show_alert(
                title=f"Failed to reload the layout of bar '{self.name}'",
                message="The bar keeps the version it shows now.",
                details=details,
            )
            return False
        self._show(item, context, path)
        self.reposition()
        logging.info("Bar %s reloaded %s", self.name, path)
        return True

    def uses(self, keys: set[str]) -> bool:
        if path_key(self.bar_file) in keys:
            return True
        return self.context is not None and bool((self.context.widget_keys | self.context.theme_keys) & keys)

    def widget_files_changed(self) -> bool:
        files = bar_widget_files(self.config)
        current = {path_key(file.path) for slot_files in files.values() for file in slot_files}
        return self.context is not None and current != self.context.widget_keys

    def _warn_about_missing_slots(self, path: Path) -> None:
        slots: set[str] = set(self.item.property("slotNames") or []) if self.item is not None else set()
        for slot in sorted(self.config.widgets.keys() - slots):
            logging.warning(
                "Bar %s has no slot '%s' in %s, so its widgets are not shown: %s",
                self.name,
                slot,
                path,
                ", ".join(self.config.widgets[slot]),
            )

    @property
    def autohide_enabled(self) -> bool:
        return self.autohide_manager is not None and self.autohide_manager.is_enabled()

    def _content_length(self) -> int:
        if self.item is None:
            return 0
        return math.ceil(self.item.implicitHeight() if self.config.vertical else self.item.implicitWidth())

    def _fits_content(self) -> bool:
        # Island bars are made to run the full screen edge, so they ignore length auto
        return self.config.length == "auto" and (self.item is None or self.item.property("edgeRadius") is None)

    def _edge_overhang(self, bar: QRect, screen: QRect) -> int:
        if self._fits_content():
            # We don't want islands of the bar's edge curves to hang in the screen area when the bar is auto-sized
            return 0
        radius = self.item.property("edgeRadius") if self.item is not None else None
        if self.config.vertical:
            spans = bar.top() == screen.top() and bar.height() == screen.height()
        else:
            spans = bar.left() == screen.left() and bar.width() == screen.width()
        return math.ceil(radius) if radius and spans else 0

    def reposition(self) -> None:
        screen = self.target_screen.geometry()
        # Auto-sized content animates inside a stable window spanning the available
        # screen edge. Content changes must not resize or reposition a sliding window.
        content_length = (
            (screen.height() if self.config.vertical else screen.width())
            if self.config.length == "auto"
            else self._content_length()
        )
        geometry = bar_geometry(self.config, screen, bar_length(self.config, screen, content_length))
        self.overhang = self._edge_overhang(geometry, screen)
        geometry.adjust(*(side * self.overhang for side in OVERHANG_SIDES[self.config.edge]))
        self.setGeometry(geometry)
        self._fit_item()
        self._update_mask()

    def _update_mask(self) -> None:
        if not self.overhang:
            if not self.mask().isEmpty():
                self.setMask(QRegion())
            return
        # Transparent pixels of this window still take clicks, so of the strip the edge curves hang in,
        # only the two corners holding the curves keep them
        size, width, height, edge = self.overhang, self.width(), self.height(), self.config.edge
        if self.config.vertical:
            mask = QRegion(size if edge == "right" else 0, 0, width - size, height)
            strip = 0 if edge == "right" else width - size
            corners = [QRegion(strip, 0, size, size), QRegion(strip, height - size, size, size)]
        else:
            mask = QRegion(0, size if edge == "bottom" else 0, width, height - size)
            strip = 0 if edge == "bottom" else height - size
            corners = [QRegion(0, strip, size, size), QRegion(width - size, strip, size, size)]
        for corner in corners:
            mask = mask.united(corner)
        if mask != self.mask():
            self.setMask(mask)

    def _on_screen_changed(self) -> None:
        self.reposition()
        if self.has_app_bar:
            self.update_app_bar()
        if self.autohide_manager is not None and self.autohide_manager.is_enabled():
            self.autohide_manager.setup_detection_zone()
        self._on_maximized_changed()

    def _follow_maximized(self) -> None:
        """Follows the maximized windows while the bar hides for them or its QML reads hasMaximizedWindow."""
        item = self.item
        read = item is not None and item.receivers(getattr(item, "hasMaximizedWindowChanged")) > 0
        wanted = self._hide_when_maximized or read
        if wanted and not self._follows_maximized:
            self._follows_maximized = True
            self._maximized_windows.changed.connect(self._on_maximized_changed)
            self._maximized_windows.follow(self)
        elif not wanted and self._follows_maximized:
            self._stop_following_maximized()
        self._on_maximized_changed()

    def _stop_following_maximized(self) -> None:
        self._follows_maximized = False
        self._maximized_windows.changed.disconnect(self._on_maximized_changed)
        self._maximized_windows.unfollow(self)

    def _on_maximized_changed(self) -> None:
        # Nearest, so a bar sliding past its screen edge still counts as on its monitor
        maximized = (
            self._follows_maximized
            and bool(self.hwnd)
            and self._maximized_windows.maximized_on(MonitorFromWindow(self.hwnd, MONITOR_DEFAULTTONEAREST))
        )
        if self.item is not None and self.item.property("hasMaximizedWindow") != maximized:
            self.item.setProperty("hasMaximizedWindow", maximized)
        if maximized == self.has_maximized_window:
            return
        self.has_maximized_window = maximized
        if not self._hide_when_maximized:
            return
        if maximized:
            self._had_autohide_before = self.autohide_enabled
            if not self._had_autohide_before:
                self.enable_autohide()
        elif not self._had_autohide_before:
            self.disable_autohide()

    @property
    def has_app_bar(self) -> bool:
        return self._app_bar.app_bar_data is not None

    def update_app_bar(self) -> None:
        margin = self.config.margin
        across = margin.left + margin.right if self.config.vertical else margin.top + margin.bottom
        self._app_bar.create_appbar(
            self.hwnd,
            APP_BAR_EDGES[self.config.edge],
            self.config.thickness + across,
            self.target_screen,
            self.target_screen.devicePixelRatio() > 1.0,
            self.name,
            self.config.reserve_space,
            self.config.always_on_top,
        )

    def remove_app_bar(self) -> None:
        self._app_bar.remove_appbar()

    def reclaim_app_bar(self) -> None:
        self._app_bar.reclaim()

    def show_bar(self) -> None:
        self._animation.show_bar()

    def hide_bar(self) -> None:
        self._animation.hide_bar()

    def enable_autohide(self) -> None:
        if self.autohide_manager is None:
            self.autohide_manager = AutoHideManager(self, self)
        if not self.autohide_manager.is_enabled():
            self.autohide_manager.setup_autohide()
        if self.context is not None:
            self.context.autoHideChanged.emit()

    def disable_autohide(self) -> None:
        if self.autohide_manager is not None:
            self.autohide_manager.cleanup()
            self.autohide_manager = None
        if not self.isVisible():
            self.show_bar()
        if self.context is not None:
            self.context.autoHideChanged.emit()

    def save_screenshot(self) -> Path | None:
        screen = self.target_screen
        area, bar = screen.geometry(), self.geometry()
        edge = self.config.edge
        if edge == "top":
            area.setBottom(bar.bottom() + SCREENSHOT_MARGIN)
        elif edge == "bottom":
            area.setTop(bar.top() - SCREENSHOT_MARGIN)
        elif edge == "left":
            area.setRight(bar.right() + SCREENSHOT_MARGIN)
        else:
            area.setLeft(bar.left() - SCREENSHOT_MARGIN)
        # With no window, grabWindow takes coordinates relative to the screen
        origin = screen.geometry().topLeft()
        shot = screen.grabWindow(
            0,  # pyright: ignore[reportArgumentType]
            area.x() - origin.x(),
            area.y() - origin.y(),
            area.width(),
            area.height(),
        )
        SCREENSHOT_DIR.mkdir(parents=True, exist_ok=True)
        path = SCREENSHOT_DIR / f"yasb_bar_{self.name}_{datetime.now():%Y%m%d_%H%M%S}.png"
        if not shot.save(str(path), "PNG"):
            logging.error("Failed to save a screenshot of bar %s to %s", self.name, path)
            return None
        logging.info("Saved a screenshot of bar %s to %s", self.name, path)
        return path

    def handle_cli(self, action: str, screen_name: str) -> None:
        if screen_name and self.target_screen.name() != screen_name:
            return
        manages_app_bar = self.config.reserve_space and not self.autohide_enabled
        if action == "show" or (action == "toggle" and not self.isVisible()):
            self.show_bar()
            if manages_app_bar and not self.has_app_bar:
                self.update_app_bar()
        elif action in ("hide", "toggle"):
            if manages_app_bar:
                self.remove_app_bar()
            self.hide_bar()

    def cleanup(self) -> None:
        self._event_service.unregister_event("handle_bar_cli", self.cli_requested)
        AppBarManager().unregister_bar(self.hwnd)
        if self._follows_maximized:
            self._stop_following_maximized()
        if self.autohide_manager is not None:
            self.autohide_manager.cleanup()
        self._animation.cleanup()
        self.remove_app_bar()
        if self._backdrop_window is not None:
            self._backdrop_window.close()
            self._backdrop_window = None
        if self.item is not None:
            self.item.setParentItem(None)
            self.item.deleteLater()
            # Windows destroys the windows of the item's popups together with this one, so Qt must delete them first
            QCoreApplication.sendPostedEvents(self.item, QEvent.Type.DeferredDelete.value)
            self.item = None

    @override
    def mousePressEvent(self, a0: QMouseEvent | None) -> None:
        # WS_EX_NOACTIVATE keeps a click on the bar from taking focus, so popups that close when they lose
        # focus learn about bar clicks from this signal
        if a0 is not None:
            self.pressed.emit(a0.position())
        super().mousePressEvent(a0)

    @override
    def closeEvent(self, a0: QCloseEvent | None) -> None:
        self.cleanup()
        super().closeEvent(a0)
