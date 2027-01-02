# pyright: reportPrivateUsage=false

import asyncio
import xml.etree.ElementTree as ET
from datetime import UTC, datetime
from types import SimpleNamespace
from typing import Any
from unittest.mock import AsyncMock, MagicMock

import pytest
from PyQt6.QtCore import pyqtBoundSignal
from PyQt6.QtGui import QGuiApplication

from core.services.community import desktop_extras
from core.services.glazewm.client import Monitor, Workspace
from core.services.glazewm.workspaces import GlazewmWorkspaceList
from core.services.notifications import center as center_module
from core.services.notifications import windows_notification as wn_module
from core.services.notifications.center import NotificationCenter
from core.services.notifications.windows_notification import (
    NotificationAction,
    NotificationItem,
    WindowsNotificationEventListener,
    _get_actions,
)
from core.utils.win32 import utils as win32_utils

SENT = datetime(2026, 10, 31, 9, 30, tzinfo=UTC)


class FakeEvents:
    def __init__(self) -> None:
        self.signals: dict[str, list[pyqtBoundSignal]] = {}
        self.sent: list[tuple[str, tuple[Any, ...]]] = []

    def register_event(self, event: str, signal: pyqtBoundSignal) -> None:
        self.signals.setdefault(event, []).append(signal)

    def unregister_event(self, event: str, signal: pyqtBoundSignal) -> None:
        self.signals[event].remove(signal)

    def emit_event(self, event: str, *args: Any) -> None:
        self.sent.append((event, args))
        for signal in self.signals.get(event, []):
            signal.emit(*args)


class FakeDnd:
    @classmethod
    def initialize_wnf_listener(cls) -> None:
        pass

    @classmethod
    def get_status(cls) -> str:
        return "disabled"

    @classmethod
    def set_status(cls, mode: str) -> None:
        pass


def _make_monitors() -> list[Monitor]:
    return [
        Monitor(
            name="DISPLAY1",
            hwnd=1,
            workspaces=[
                Workspace(name="1", display_name="one", focus=False, is_displayed=False, num_windows=1),
                Workspace(name="2", display_name="two", focus=False, is_displayed=False, num_windows=1),
                Workspace(name="3", display_name="scratchpad", focus=True, is_displayed=True, num_windows=1),
                Workspace(name="scratchpad", display_name="pad", focus=False, is_displayed=False, num_windows=1),
            ],
        )
    ]


def test_excluded_workspaces_matches_exact_name_and_filters_list(qapp: QGuiApplication) -> None:
    model = GlazewmWorkspaceList()
    model.setProperty("monitorExclusive", False)
    model.setProperty("excludedWorkspaces", ["scratchpad"])
    model._on_data(_make_monitors())

    names = [ws["name"] for ws in model.property("workspaces")]
    # "3" has display_name="scratchpad" so it MUST remain visible
    assert names == ["1", "2", "3"]


def test_switch_workspace_with_exclusions_cycles_visible_order(qapp: QGuiApplication) -> None:
    model = GlazewmWorkspaceList()
    model.setProperty("monitorExclusive", False)
    model.setProperty("excludedWorkspaces", ["scratchpad"])
    model._on_data(_make_monitors())

    fake_client = MagicMock()
    model._shared = SimpleNamespace(client=fake_client)  # type: ignore[assignment]
    model._connected = True

    # Current focused workspace is "3" (index 2 of ["1", "2", "3"])
    model.switchWorkspace(-1)  # next wraps to "1"
    fake_client.activate_workspace.assert_called_with("1")

    model.switchWorkspace(1)  # prev goes to "2"
    fake_client.activate_workspace.assert_called_with("2")

    fake_client.focus_next_workspace_global.assert_not_called()
    fake_client.focus_prev_workspace_global.assert_not_called()


def test_switch_workspace_without_exclusions_keeps_default_behavior(qapp: QGuiApplication) -> None:
    model = GlazewmWorkspaceList()
    model.setProperty("monitorExclusive", False)
    model._on_data(_make_monitors())

    fake_client = MagicMock()
    model._shared = SimpleNamespace(client=fake_client)  # type: ignore[assignment]
    model._connected = True

    model.switchWorkspace(-1)
    fake_client.focus_next_workspace_global.assert_called_once()
    model.switchWorkspace(1)
    fake_client.focus_prev_workspace_global.assert_called_once()


def test_get_actions_parses_toast_buttons_and_skips_context_menu() -> None:
    xml = ET.fromstring(
        """
        <toast>
          <actions>
            <action content="Reply" arguments="reply:42" activationType="background" />
            <action content="Open" arguments="open:42" />
            <action content="Mute" arguments="mute:42" placement="contextMenu" />
            <action content="" arguments="empty-label" />
            <action content="NoArgs" />
          </actions>
        </toast>
        """
    )
    assert _get_actions(xml) == (
        NotificationAction(id="reply:42", label="Reply", activation_type="background"),
        NotificationAction(id="open:42", label="Open", activation_type="foreground"),
    )


def test_notification_center_exposes_and_invokes_actions(
    qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch
) -> None:
    events = FakeEvents()
    monkeypatch.setattr(center_module, "EventService", lambda: events)
    monkeypatch.setattr(center_module, "DndService", FakeDnd)
    monkeypatch.setattr(center_module, "_listener", SimpleNamespace(total_notifications=1))

    center = NotificationCenter()
    notif = NotificationItem(
        id=7,
        aumid="Contoso.Mail",
        app_name="Mail",
        title="Hi",
        body="Body",
        created_at=SENT,
        actions=(NotificationAction(id="snooze", label="Snooze", activation_type="background"),),
    )
    events.emit_event("WindowsNotificationsChanged", [notif])

    entry = center.property("notifications")[0]
    assert entry["actions"] == [{"id": "snooze", "label": "Snooze"}]

    events.sent.clear()
    center.invokeAction(7, "missing")
    assert events.sent == []

    center.invokeAction(7, "snooze")
    assert events.sent == [("WindowsNotificationInvokeAction", (notif, "snooze"))]


def test_desktop_extras_window_process_name_passes_hwnd(monkeypatch: pytest.MonkeyPatch) -> None:
    seen: list[int] = []

    def fake_info(hwnd: int) -> dict[str, Any]:
        seen.append(hwnd)
        return {"name": "notepad.exe", "pid": 4242, "path": r"C:\Windows\notepad.exe"}

    monkeypatch.setattr(win32_utils, "get_process_info", fake_info)
    assert desktop_extras._window_process_name(0) == ""
    assert desktop_extras._window_process_name(1234) == "notepad.exe"
    assert seen == [1234]


def test_app_menu_service_respects_excluded_processes(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(desktop_extras, "GetForegroundWindow", lambda: 999)
    monkeypatch.setattr(win32_utils, "get_process_info", lambda hwnd: {"name": "Code.exe", "pid": 1, "path": None})
    read_calls: list[int] = []
    monkeypatch.setattr(
        desktop_extras,
        "_read_win32_menubar",
        lambda hwnd, max_items: read_calls.append(hwnd) or [{"title": "File", "children": []}],
    )

    svc = desktop_extras.AppMenuService()
    try:
        svc.active = False
        svc.excludedProcesses = ["code.exe"]
        svc.refresh()
        assert svc.appName == ""
        assert svc.items == []
        assert read_calls == []
    finally:
        svc.deleteLater()


def test_switch_workspace_prefers_focused_over_other_monitor_displayed(qapp: QGuiApplication) -> None:
    model = GlazewmWorkspaceList()
    model.setProperty("monitorExclusive", True)
    model.setProperty("excludedWorkspaces", ["scratchpad"])
    model._workspaces = [
        {"name": "1", "displayName": "1", "focused": False, "displayed": True, "windowCount": 1},
        {"name": "2", "displayName": "2", "focused": False, "displayed": False, "windowCount": 1},
        {"name": "3", "displayName": "3", "focused": True, "displayed": True, "windowCount": 1},
    ]

    fake_client = MagicMock()
    model._shared = SimpleNamespace(client=fake_client)  # type: ignore[assignment]
    model._connected = True

    # Focused workspace is "3" (index 2); must NOT pick another monitor's displayed "1" (index 0)
    model.switchWorkspace(1)  # prev -> "2"
    fake_client.activate_workspace.assert_called_with("2")


def test_notification_activation_type_background_is_case_insensitive(monkeypatch: pytest.MonkeyPatch) -> None:
    xml = ET.fromstring(
        """
        <toast>
          <actions>
            <action content="Snooze" arguments="snooze:1" activationType="Background" />
          </actions>
        </toast>
        """
    )
    actions = _get_actions(xml)
    assert actions == (NotificationAction(id="snooze:1", label="Snooze", activation_type="background"),)

    monkeypatch.setattr(wn_module, "activate_toast", lambda *args: True)
    listener = WindowsNotificationEventListener.__new__(WindowsNotificationEventListener)
    remove = AsyncMock()
    monkeypatch.setattr(listener, "_remove", remove)
    item = NotificationItem(
        id=9,
        aumid="Contoso.App",
        app_name="App",
        title="Title",
        body="Body",
        created_at=SENT,
        actions=(NotificationAction(id="snooze:1", label="Snooze", activation_type="Background"),),
    )
    asyncio.run(listener._invoke_action(item, "snooze:1"))
    remove.assert_not_awaited()
