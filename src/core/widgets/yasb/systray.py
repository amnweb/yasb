import json
import logging
import re
import threading
from typing import Any, override
from uuid import UUID

from PyQt6.QtCore import (
    QPoint,
    Qt,
    QThread,
    QTimer,
    pyqtSlot,
)
from PyQt6.QtWidgets import (
    QApplication,
    QFrame,
    QHBoxLayout,
    QLayout,
    QMenu,
    QPushButton,
)

from core.bar_helper import AppBarManager
from core.utils.system import app_data_path
from core.utils.utilities import refresh_widget_style
from core.utils.win32.bindings.user32 import IsWindow, RegisterWindowMessage, SendNotifyMessage
from core.utils.win32.constants import (
    HWND_BROADCAST,
    NIF_GUID,
    NIF_ICON,
    NIF_INFO,
    NIF_MESSAGE,
    NIF_STATE,
    NIF_TIP,
)
from core.utils.win32.undocumented import TRAY_BATTERY_ICON_GUID, TRAY_NETWORK_ICON_GUID, TRAY_VOLUME_ICON_GUID
from core.utils.win32.utils import apply_qmenu_style, get_windows_host_arch, is_running_under_emulation
from core.validation.widgets.yasb.systray import SystrayWidgetConfig
from core.widgets.base import BaseWidget
from core.widgets.services.systray.systray_hook import SystrayHook
from core.widgets.services.systray.systray_monitor import IconData, SystrayMonitor
from core.widgets.services.systray.systray_popup import SystrayPopup
from core.widgets.services.systray.systray_widget import DropWidget, IconState, IconWidget
from core.widgets.services.systray.utils import hook_dll_exists

logger = logging.getLogger("systray_widget")


class SystrayMonitorThread(QThread):
    """Separate thread to run SystrayMonitorClient"""

    def __init__(self, client: SystrayMonitor):
        super().__init__()
        self.client = client

    @override
    def run(self):
        threading.current_thread().name = "SystrayMonitor"
        logger.debug("Systray monitor thread is starting...")
        self.client.run()


class SystrayHookThread(QThread):
    """Separate thread to run SystrayHookClient"""

    def __init__(self, client: SystrayHook):
        super().__init__()
        self.client = client

    @override
    def run(self):
        threading.current_thread().name = "SystrayHook"
        logger.debug("Systray hook thread is starting...")
        self.client.run()


class SystrayWidget(BaseWidget):
    validation_schema = SystrayWidgetConfig
    _systray_client_instance = None
    _systray_client_thread = None
    _systray_refresh_signal = None
    _systray_about_to_quit_signal = None

    @classmethod
    def systray_monitor_hwnd(cls) -> int | None:
        client = cls._systray_client_instance
        if isinstance(client, SystrayMonitor) and client.hwnd:
            return client.hwnd
        return None

    @classmethod
    def get_monitor_instance(cls, hook: bool = False):
        """
        Since we don't want multiple systray monitors or hooks,
        we create a single instance of the SystrayMonitor or SystrayHook and use it for all widgets.
        """
        if cls._systray_client_instance is None:
            if hook:
                cls._systray_client_instance = SystrayHook()
                cls._systray_client_thread = SystrayHookThread(cls._systray_client_instance)
            else:
                cls._systray_client_instance = SystrayMonitor()
                cls._systray_client_thread = SystrayMonitorThread(cls._systray_client_instance)

        return (
            cls._systray_client_instance,
            cls._systray_client_thread,
        )

    def __init__(self, config: SystrayWidgetConfig):
        super().__init__(class_name=config.class_name)
        self.config = config

        self.filtered_guids: set[UUID] = set()
        if not self.config.show_battery:
            self.filtered_guids.add(TRAY_BATTERY_ICON_GUID)
        if not self.config.show_volume:
            self.filtered_guids.add(TRAY_VOLUME_ICON_GUID)
        if not self.config.show_network:
            self.filtered_guids.add(TRAY_NETWORK_ICON_GUID)

        self.hidden_icons_lower: list[str] = [h.lower() for h in self.config.hide_icons]

        IconWidget.icon_size = self.config.icon_size
        IconWidget.enable_tooltips = self.config.tooltip
        IconWidget.pin_modifier_key = {
            "ctrl": Qt.KeyboardModifier.ControlModifier,
            "alt": Qt.KeyboardModifier.AltModifier,
            "shift": Qt.KeyboardModifier.ShiftModifier,
        }.get(self.config.pin_click_modifier.lower(), Qt.KeyboardModifier.AltModifier)

        self.icons: list[IconWidget] = []
        self.current_state: dict[str, IconState] = {}
        self.screen_id: str | None = None

        # This timer will check if icons are still valid and have actual process attached
        self.icon_check_timer = QTimer(self)
        self.icon_check_timer.timeout.connect(self.check_icons)
        self.icon_check_timer.start(5000)

        self.refresh_systray_timer = QTimer(self)
        self.refresh_systray_timer.timeout.connect(self.refresh_systray)
        self.refresh_systray_timer.setInterval(200)
        self.refresh_systray_timer.setSingleShot(True)

        self.sort_timer = QTimer(self)
        self.sort_timer.timeout.connect(self.sort_icons)
        self.sort_timer.setSingleShot(True)

        self.pinned_vis_check_timer = QTimer(self)
        self.pinned_vis_check_timer.timeout.connect(self.update_pinned_widget_visibility)
        self.pinned_vis_check_timer.setSingleShot(True)

        self.widget_container_layout = QHBoxLayout()
        self.widget_container_layout.setSpacing(0)
        self.widget_container_layout.setContentsMargins(0, 0, 0, 0)

        self.widget_container = QFrame(self)
        self.widget_container.setLayout(self.widget_container_layout)
        self.widget_container.setProperty("class", "widget-container")

        self.unpinned_vis_btn = QPushButton(self)
        self.unpinned_vis_btn.setCheckable(True)
        self.unpinned_vis_btn.setFocusPolicy(Qt.FocusPolicy.NoFocus)
        self.unpinned_vis_btn.clicked.connect(self.toggle_unpinned_widget_visibility)
        self.unpinned_vis_btn.setContextMenuPolicy(Qt.ContextMenuPolicy.CustomContextMenu)
        self.unpinned_vis_btn.customContextMenuRequested.connect(self.show_context_menu)

        self.unpinned_widget = DropWidget(self)
        self.unpinned_layout = self.unpinned_widget.main_layout

        self.pinned_widget = DropWidget(self)
        self.pinned_widget.setMinimumWidth(16)
        self.pinned_layout = self.pinned_widget.main_layout

        self.pinned_widget.setProperty("class", "pinned-container")
        self.pinned_widget.setProperty("forceshow", False)
        self.unpinned_widget.setProperty("class", "unpinned-container")
        self.unpinned_vis_btn.setProperty("class", "unpinned-visibility-btn")

        self.unpinned_widget.drag_started.connect(self.on_unpinned_drag_started)
        self.unpinned_widget.drag_ended.connect(self.on_drag_ended)
        self.pinned_widget.drag_started.connect(self.on_pinned_drag_started)
        self.pinned_widget.drag_ended.connect(self.on_drag_ended)

        if self.config.show_in_popup:
            # Popup mode: unpinned icons shown in a popup grid
            self._systray_popup = SystrayPopup(
                parent=self,
                toggle_btn=self.unpinned_vis_btn,
                popup_config=self.config.popup,
                icons_per_row=self.config.icons_per_row,
                label_collapsed=self.config.label_collapsed,
            )

            # Reassign unpinned references to the popup container
            self._original_unpinned_widget = self.unpinned_widget
            self._original_unpinned_widget.hide()
            self._original_unpinned_widget.setParent(None)
            self.unpinned_widget = self._systray_popup
            self.unpinned_layout = self._systray_popup.grid_widget.main_layout

            # Connect popup grid drag signals
            self._systray_popup.grid_widget.drag_started.connect(self.on_unpinned_drag_started)
            self._systray_popup.grid_widget.drag_ended.connect(self.on_drag_ended)

            # Only pinned widget and button go in the bar
            self.widget_container_layout.addWidget(self.pinned_widget)
            if self.config.label_position == "left":
                self.widget_container_layout.insertWidget(0, self.unpinned_vis_btn)
            else:
                self.widget_container_layout.insertWidget(-1, self.unpinned_vis_btn)

            self.unpinned_vis_btn.setVisible(True)
        else:
            # Inline mode
            self.widget_container_layout.addWidget(self.unpinned_widget)
            self.widget_container_layout.addWidget(self.pinned_widget)

            if self.config.label_position == "left":
                self.widget_container_layout.insertWidget(0, self.unpinned_vis_btn)
            else:
                self.widget_container_layout.insertWidget(-1, self.unpinned_vis_btn)

            self.unpinned_vis_btn.setVisible(self.config.show_unpinned_button)

        self.widget_layout.addWidget(self.widget_container)

        QTimer.singleShot(0, self.load_state)
        if self.config.use_hook:
            self.setup_client()
            self.set_containers_visibility()
        else:
            QTimer.singleShot(0, self.setup_client)
            QTimer.singleShot(0, self.set_containers_visibility)

    def show_context_menu(self, pos: QPoint):
        """Show the context menu for the unpinned visibility button"""
        menu = QMenu(self.window())
        apply_qmenu_style(menu)
        menu.setProperty("class", "context-menu")
        menu.setContentsMargins(0, 0, 0, 0)
        menu.setLayoutDirection(Qt.LayoutDirection.LeftToRight)
        refresh_action = menu.addAction("Refresh Systray")
        if not refresh_action:
            return
        refresh_action.triggered.connect(self.refresh_systray)

        menu.popup(self.unpinned_vis_btn.mapToGlobal(pos))
        try:
            menu.activateWindow()
        except Exception:
            pass

    def refresh_systray(self):
        """Refresh the icons by sending a message to the tray monitor"""
        mgr = AppBarManager()
        mgr.suppress()
        taskbar_created_msg = RegisterWindowMessage("TaskbarCreated")
        SendNotifyMessage(HWND_BROADCAST, taskbar_created_msg, 0, 0)
        logger.debug("Sending TaskbarCreated message: %s", taskbar_created_msg)
        QTimer.singleShot(0, mgr.unsuppress)
        logger.debug("Systray icons refreshed")

    def setup_client(self):
        """Setup the tray monitor client and connect signals"""
        is_platform_supported = get_windows_host_arch() in ("AMD64", "ARM64")
        if self.config.use_hook:
            if is_running_under_emulation():
                logger.debug("Running under emulation. Systray hook disabled; falling back to legacy mode.")
                self.config.use_hook = False
            elif not is_platform_supported:
                logger.debug("Platform not supported by systray hook. Reverting to legacy mode.")
                self.config.use_hook = False
            elif not hook_dll_exists():
                logger.warning("Systray hook DLL missing. Reverting to legacy mode.")
                self.config.use_hook = False

        systray_client, systray_thread = SystrayWidget.get_monitor_instance(self.config.use_hook)

        systray_client.icon_modified.connect(self.on_icon_modified)
        systray_client.icon_deleted.connect(self.on_icon_deleted)

        if SystrayWidget._systray_refresh_signal is None:
            SystrayWidget._systray_refresh_signal = systray_client.update_icons.connect(
                self.refresh_systray_timer.start
            )

        app_inst = QApplication.instance()
        if app_inst is not None:
            app_inst.aboutToQuit.connect(self.save_state)

            if SystrayWidget._systray_about_to_quit_signal is None:
                SystrayWidget._systray_about_to_quit_signal = app_inst.aboutToQuit.connect(self._cleanup_threads)

        if systray_thread is not None and not systray_thread.isRunning():
            systray_thread.start()

    @classmethod
    def _cleanup_threads(cls):
        """Cleanup destroy Win32 message loop threads before app quit"""
        try:
            if cls._systray_client_instance is not None:
                cls._systray_client_instance.destroy()
                cls._systray_client_instance = None

            if cls._systray_client_thread is not None and cls._systray_client_thread.isRunning():
                cls._systray_client_thread.wait(3000)
                cls._systray_client_thread = None

        except Exception as e:
            logger.debug("Error during thread cleanup: %s", e)

    def set_containers_visibility(self):
        """Update the containers visibility based on the show_unpinned_button setting"""
        if self.config.show_in_popup:
            self.unpinned_vis_btn.setChecked(False)
            self.unpinned_vis_btn.setText(self.config.label_collapsed)
        else:
            self.unpinned_vis_btn.setChecked(self.config.show_unpinned)
            self.unpinned_vis_btn.setText(
                self.config.label_expanded if self.config.show_unpinned else self.config.label_collapsed
            )
            self.unpinned_widget.setVisible(self.config.show_unpinned or not self.config.show_unpinned_button)

    @pyqtSlot(int)
    def on_pinned_drag_started(self, icon_width: int = 0):
        self.on_drag_started(icon_width, from_pinned=True)

    @pyqtSlot(int)
    def on_unpinned_drag_started(self, icon_width: int = 0):
        self.on_drag_started(icon_width, from_pinned=False)

    def on_drag_started(self, icon_width: int = 0, from_pinned: bool = False):
        """Handle drag started signal for drag-and-drop functionality"""
        if self.config.show_in_popup and from_pinned and not self._systray_popup.is_visible:
            # Keep the unpinned grid available as a drop target while dragging from pinned.
            self._systray_popup.open(self.config.label_expanded)
        if self.config.show_in_popup and from_pinned:
            self._systray_popup.grid_widget.set_drop_target_style(True)

        # Always show pinned widget during drag operations
        self.update_pinned_widget_visibility(force_show=True)
        # When pinned container is empty, expand it to match one icon button size
        if self.is_layout_empty(self.pinned_layout):
            if icon_width > 0:
                self.pinned_widget.setMinimumWidth(icon_width)
            self.pinned_widget.set_drop_target_style(True)

    @pyqtSlot()
    def on_drag_ended(self):
        """Handle drag ended signal for drag-and-drop functionality"""
        if self.config.show_in_popup:
            self._systray_popup.grid_widget.set_drop_target_style(False)

        # Clear drop-target indicator and restore min width
        self.pinned_widget.set_drop_target_style(False)
        self.pinned_widget.setMinimumWidth(16)
        self.update_pinned_widget_visibility()

    def _is_hidden_icon(self, data: IconData) -> bool:
        if not self.hidden_icons_lower:
            return False
        return data.exe.lower() in self.hidden_icons_lower

    @pyqtSlot(IconData)
    def on_icon_modified(self, data: IconData):
        """Handle icon modified signal sent by the tray monitor"""
        if data.guid in self.filtered_guids:
            return
        if self._is_hidden_icon(data):
            return
        icon = self.find_icon(data.guid, data.hWnd, data.uID)
        if icon is None:
            icon = IconWidget()
            icon._tray_owner = self
            icon.data = IconData()
            icon.pinned_changed.connect(self.on_icon_pinned_changed)
            icon.icon_moved.connect(self.on_icon_moved)
            self.icons.append(icon)

            # Check if the saved data exists for the icon by uuid and exe path
            id = str(data.guid) if data.guid is not None else data.exe_path
            saved_data = self.current_state.get(
                id,
                self.current_state.get(
                    data.exe_path,
                    IconState(index=-1, is_pinned=False),
                ),
            )

            # Place the new icon in the correct layout and index
            icon.is_pinned = saved_data.is_pinned
            if saved_data.is_pinned:
                self.pinned_layout.addWidget(icon)
            else:
                self._add_icon_to_unpinned(icon)

            # After a short delay (if no new icons are added) - re-sort the icons once
            self.sort_timer.start(1000)
        self.update_icon_data(icon.data, data)
        icon.update_icon()
        was_hidden = icon.isHidden()
        icon.setHidden(data.uFlags & NIF_STATE != 0 and data.dwState == 1)
        if placement := getattr(self, "_tray_placement", None):
            placement.restore_icon(icon)
        if self.config.show_in_popup and was_hidden != icon.isHidden():
            self._relayout_popup_grid()
        self.pinned_vis_check_timer.start(300)

    @pyqtSlot(IconData)
    def on_icon_deleted(self, data: IconData) -> None:
        """Handles the icon deleted signal sent by the tray monitor"""
        icon = self.find_icon(data.guid, data.hWnd, data.uID)
        if icon is not None:
            if placement := getattr(self, "_tray_placement", None):
                placement.remove_icon(icon)
            self.icons.remove(icon)
            icon.hide()
            icon.deleteLater()
            if self.config.show_in_popup:
                self._relayout_popup_grid()
            self.pinned_vis_check_timer.start(300)

    @pyqtSlot(object)
    def on_icon_pinned_changed(self, icon: IconWidget):
        """Handles the icon pinned changed signal sent when user [Mod]+Clicks on the icon"""
        if (placement := getattr(self, "_tray_placement", None)) and not placement.forget(icon):
            return
        if not icon.is_pinned:
            self.pinned_layout.addWidget(icon)
            icon.is_pinned = True
        else:
            self._add_icon_to_unpinned(icon)
            icon.is_pinned = False
        icon.show()
        if self.config.show_in_popup:
            self._relayout_popup_grid()
        self.pinned_widget.refresh_styles()
        self.save_state()
        self.update_pinned_widget_visibility()

    @pyqtSlot(object)
    def on_icon_moved(self, icon: IconWidget):
        """Handle icon moved signal"""
        if (placement := getattr(self, "_tray_placement", None)) and not placement.forget(icon):
            placement.restore_icon(icon)
            return
        icon.is_pinned = self.pinned_layout.indexOf(icon) != -1
        if self.config.show_in_popup:
            self._relayout_popup_grid()
        self.pinned_widget.refresh_styles()
        self.save_state()

    def find_icon(self, uuid: UUID | None, hwnd: int, uID: int) -> IconWidget | None:
        """Find an icon by its uuid or hwnd and uID"""
        if uuid is not None:
            for icon in self.icons:
                if icon.data is None or icon.data.guid is None:
                    continue
                if icon.data.guid == uuid:
                    return icon
        for icon in self.icons:
            if icon.data is None:
                continue
            if icon.data.hWnd == hwnd and icon.data.uID == uID:
                return icon

    def check_icons(self):
        """Check if any icons are still valid and have actual process attached"""
        icons_changed = False
        for icon in self.icons[:]:
            if icon.data is not None and not IsWindow(icon.data.hWnd):
                if placement := getattr(self, "_tray_placement", None):
                    placement.remove_icon(icon)
                self.icons.remove(icon)
                icon.hide()
                icon.deleteLater()
                icons_changed = True

        if icons_changed:
            if self.config.show_in_popup:
                self._relayout_popup_grid()
            self.pinned_vis_check_timer.start(300)

    def update_icon_data(self, old_data: IconData | None, new_data: IconData):
        """Update the icon data with the new data received from the tray monitor"""
        if old_data is None:
            return

        direct_attributes = [
            "message_type",
            "hWnd",
            "uID",
            "uFlags",
            "icon_image",
            "exe",
            "exe_path",
        ]
        for attr in direct_attributes:
            if attr in ("hWnd", "uID"):
                continue
            setattr(old_data, attr, getattr(new_data, attr))
        old_data.hWnd = new_data.hWnd or old_data.hWnd
        old_data.uID = new_data.uID or old_data.uID
        if 0 < new_data.uVersion <= 4:
            old_data.uVersion = new_data.uVersion

        flag_dependent_attrs = {
            NIF_MESSAGE: ["uCallbackMessage"],
            NIF_ICON: ["hIcon"],
            NIF_TIP: ["szTip"],
            NIF_STATE: ["dwState", "dwStateMask"],
            NIF_GUID: ["guid"],
            NIF_INFO: ["dwInfoFlags", "szInfoTitle", "szInfo", "uTimeout"],
        }

        for flag, attrs in flag_dependent_attrs.items():
            if new_data.uFlags & flag:
                for attr in attrs:
                    setattr(old_data, attr, getattr(new_data, attr))

    def is_layout_empty(self, layout: QLayout):
        """Check if a layout has any visible widgets."""
        for i in range(layout.count()):
            item = layout.itemAt(i)
            if item and (w := item.widget()) and not w.isHidden():
                return False
        return True

    def update_pinned_widget_visibility(self, force_show: bool = False):
        """
        Update the visibility of the pinned widget based on its content.
        If force_show is True, the widget will be shown regardless of content.
        """
        is_empty = self.is_layout_empty(self.pinned_layout)
        self.pinned_widget.setVisible(not is_empty or force_show)
        if force_show and is_empty:
            self.pinned_widget.setProperty("forceshow", True)
            refresh_widget_style(self.pinned_widget)
        elif self.pinned_widget.property("forceshow") and not is_empty:
            self.pinned_widget.setProperty("forceshow", False)
            refresh_widget_style(self.pinned_widget)

    def toggle_unpinned_widget_visibility(self):
        """On button click, toggle the visibility of the unpinned widget."""
        if self.config.show_in_popup:
            self._systray_popup.toggle(self.config.label_expanded)
        else:
            if self.unpinned_vis_btn.isChecked():
                self.unpinned_widget.setVisible(True)
                self.unpinned_vis_btn.setText(self.config.label_expanded)
            else:
                self.unpinned_widget.setVisible(False)
                self.unpinned_vis_btn.setText(self.config.label_collapsed)

    def sort_icons(self):
        """Sorts pinned and unpinned widgets based on their state index"""
        unpinned = self.get_widgets_from_layout(self.unpinned_layout)
        pinned = self.get_widgets_from_layout(self.pinned_layout)

        def get_sort_index(widget: IconWidget):
            if widget.data is None:
                return 9999
            if widget.data.guid is not None:
                index = self.current_state.get(str(widget.data.guid))
            else:
                index = self.current_state.get(widget.data.exe_path)
            return index.index if index is not None else 9999

        unpinned.sort(key=get_sort_index)
        pinned.sort(key=get_sort_index)

        if self.config.show_in_popup:
            self._systray_popup.sort_unpinned(unpinned)
        elif isinstance(self.unpinned_layout, QHBoxLayout):
            for index, widget in enumerate(unpinned):
                self.unpinned_layout.insertWidget(index, widget)

        if isinstance(self.pinned_layout, QHBoxLayout):
            for index, widget in enumerate(pinned):
                self.pinned_layout.insertWidget(index, widget)

    def update_current_state(self):
        visible = {
            True: self._visible_state_keys(self.pinned_layout),
            False: self._visible_state_keys(self.unpinned_layout),
        }
        for is_pinned, keys in visible.items():
            moved_out = set(visible[not is_pinned])
            saved = sorted(
                (k for k, s in self.current_state.items() if s.is_pinned == is_pinned and k not in moved_out),
                key=lambda k: self.current_state[k].index,
            )
            on_screen = iter(keys)
            order = [next(on_screen) if k in keys else k for k in saved]
            order += on_screen
            for index, key in enumerate(order):
                self.current_state[key] = IconState(is_pinned=is_pinned, index=index)

    def _visible_state_keys(self, layout: QLayout) -> list[str]:
        keys = [
            str(w.data.guid) if w.data.guid is not None else w.data.exe_path
            for w in self.get_widgets_from_layout(layout)
            if w.data is not None and not w.isHidden()
        ]
        return list(dict.fromkeys(keys))

    def save_state(self):
        """Save the current icon position and pinned state to disk."""
        self.update_current_state()
        file_path = app_data_path(f"systray_state_{self.screen_id}.json")
        logger.debug("Saving state to %s", file_path)
        saved_state: dict[str, Any] = {}
        try:
            with open(file_path, encoding="utf-8") as f:
                saved_state = json.load(f)
        except json.JSONDecodeError:
            logger.debug("State file decode error. Ignoring.")
        except FileNotFoundError:
            logger.debug("State file not found.")
        # Merging the saved state with current state before saving it to disk
        new_state = saved_state | {k: v.__dict__ for k, v in self.current_state.items()}
        with open(file_path, "w", encoding="utf-8") as f:
            f.write(json.dumps(new_state, indent=2))

    def load_state(self):
        """Load the saved icon position and pinned state from disk."""
        self.get_screen_id()
        file_path = app_data_path(f"systray_state_{self.screen_id}.json")
        logger.debug("Loading state from %s", file_path)
        self.current_state = {}
        try:
            with open(file_path, encoding="utf-8") as f:
                state = json.load(f)
                for k, v in state.items():
                    self.current_state[k] = IconState.from_dict(v)
        except json.JSONDecodeError:
            logger.debug("State file decode error. Ignoring.")
        except FileNotFoundError:
            logger.debug("State file not found.")
        self.update_current_state()

    def get_screen_id(self):
        """Get the screen id for the current systray widget instance"""
        screen = self.screen()
        if screen is not None:
            raw_id = f"{screen.manufacturer()}{screen.name()}{screen.serialNumber()}".upper()
            self.screen_id = re.sub(r"\W+", "", raw_id)
            return self.screen_id

    def get_widgets_from_layout(self, layout: QLayout) -> list[IconWidget]:
        """Get all the widgets from a layout."""
        widgets: list[IconWidget] = []
        for i in range(layout.count()):
            item = layout.itemAt(i)
            if item is not None and (w := item.widget()) and isinstance(w, IconWidget):
                widgets.append(w)
        return widgets

    def _add_icon_to_unpinned(self, icon: IconWidget):
        """Add an icon to the unpinned container, using grid layout in popup mode."""
        if self.config.show_in_popup:
            self._systray_popup.add_icon(icon)
        else:
            self.unpinned_layout.addWidget(icon)

    def _relayout_popup_grid(self):
        """Relayout all unpinned icons in the popup grid after add/remove/reorder."""
        if not self.config.show_in_popup:
            return
        self._systray_popup.relayout_grid()
