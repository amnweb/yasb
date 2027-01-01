import importlib
import os

from PyQt6 import sip
from PyQt6.QtCore import QObject, pyqtSlot

_SERVICES: dict[str, tuple[str, str]] = {
    "ClaudeUsageMonitor": ("core.services.claude_usage.service", "ClaudeUsageMonitor"),
    "CodexUsageMonitor": ("core.services.codex_usage.service", "CodexUsageMonitor"),
    "CopilotUsageMonitor": ("core.services.copilot.service", "CopilotUsageMonitor"),
    "GlucoseService": ("core.services.glucose.service", "GlucoseService"),
    "LibreHardwareMonitor": ("core.services.libre_monitor.service", "LibreHardwareMonitor"),
    "NotesStore": ("core.services.notes.service", "NotesStore"),
    "PomodoroTimer": ("core.services.pomodoro.service", "PomodoroTimer"),
    "TodoList": ("core.services.todo.service", "TodoList"),
    "VSCodeRecents": ("core.services.vscode.recents", "VSCodeRecents"),
    "WhkdService": ("core.services.whkd.service", "WhkdService"),
    "WindowControls": ("core.services.active_window.controls", "WindowControls"),
    "LockKeysService": ("core.services.community.system_utils", "LockKeysService"),
    "CaffeineService": ("core.services.community.system_utils", "CaffeineService"),
    "PrivacyService": ("core.services.community.system_utils", "PrivacyService"),
    "ClipboardService": ("core.services.community.system_utils", "ClipboardService"),
    "ColorPickerService": ("core.services.community.system_utils", "ColorPickerService"),
    "UsbEjectService": ("core.services.community.system_utils", "UsbEjectService"),
    "MobileDataService": ("core.services.community.system_utils", "MobileDataService"),
    "RssFeedService": ("core.services.community.net_feeds", "RssFeedService"),
    "MarketTickerService": ("core.services.community.net_feeds", "MarketTickerService"),
    "AppMenuService": ("core.services.community.desktop_extras", "AppMenuService"),
    "LeopardWmService": ("core.services.community.desktop_extras", "LeopardWmService"),
}

# Keep Python QObject subclass wrappers alive until C++/QML destroys the underlying object;
# otherwise SIP drops the dynamic QMetaObject on return from a QObject-typed pyqtSlot.
_LIVE_SERVICES: dict[int, QObject] = {}


def create_widget_service(name: str, parent: QObject | None = None) -> QObject | None:
    """Lazily instantiate a named widget service QObject without consuming QML type-registration slots."""
    target = _SERVICES.get(name)
    if target is None:
        return None
    module_name, attr = target
    cls = getattr(importlib.import_module(module_name), attr)
    service = cls(parent=parent)
    key = int(sip.unwrapinstance(service))
    _LIVE_SERVICES[key] = service
    service.destroyed.connect(lambda _obj=None, k=key, store=_LIVE_SERVICES: store.pop(k, None))
    return service


class Environment(QObject):
    """Environment variables and lazy widget service creation for QML."""

    @pyqtSlot(str, result="QString")
    def value(self, name: str) -> str:
        """The variable's value, or "" when it is not set."""
        return os.environ.get(name, "")

    @pyqtSlot(str, QObject, result=QObject)
    def createService(self, name: str, parent: QObject | None = None) -> QObject | None:
        return create_widget_service(name, parent)
