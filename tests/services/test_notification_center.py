# pyright: reportPrivateUsage=false

import gc
from datetime import UTC, datetime
from types import SimpleNamespace
from typing import Any

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QCoreApplication, QEvent, QMetaObject, QObject, QUrl, pyqtBoundSignal
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine, QQmlProperty
from PyQt6.QtQuick import QQuickItem, QQuickWindow

from core.qml_types import register_qml_types
from core.services.notifications import center as center_module
from core.services.notifications.center import NotificationCenter
from core.services.notifications.windows_notification import NotificationItem
from core.utils.icons.service import IconService
from core.widget_files import BUILTIN_WIDGETS_DIR
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait

SENT = datetime(2026, 10, 31, 9, 30, tzinfo=UTC)


class Events:
    """Stands in for EventService: records what the widget sends and lets a test send to it."""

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


class Dnd:
    status = "disabled"
    written: list[str] = []

    @classmethod
    def initialize_wnf_listener(cls) -> None:
        pass

    @classmethod
    def get_status(cls) -> str:
        return cls.status

    @classmethod
    def set_status(cls, mode: str) -> None:
        cls.written.append(mode)


@pytest.fixture
def events(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch) -> Events:
    events = Events()
    Dnd.status = "disabled"
    Dnd.written = []
    monkeypatch.setattr(center_module, "EventService", lambda: events)
    monkeypatch.setattr(center_module, "DndService", Dnd)
    monkeypatch.setattr(center_module, "_listener", SimpleNamespace(total_notifications=3))
    return events


def item(notification_id: int, aumid: str = "Contoso.Mail", **fields: Any) -> NotificationItem:
    return NotificationItem(
        id=notification_id,
        aumid=aumid,
        app_name=fields.pop("app_name", "Mail"),
        title=fields.pop("title", f"Message {notification_id}"),
        body=fields.pop("body", "Hello"),
        created_at=SENT,
        **fields,
    )


def test_it_starts_with_the_listeners_count_and_asks_for_the_list(events: Events):
    center = NotificationCenter()
    assert center.property("count") == 3
    assert events.sent == [("WindowsNotificationRefresh", ("",))]
    events.emit_event("WindowsNotificationUpdate", 5)
    assert center.property("count") == 5


def test_notifications_reach_qml_as_plain_entries(events: Events):
    center = NotificationCenter()
    events.emit_event(
        "WindowsNotificationsChanged",
        [item(4, logo=r"C:\Art\logo.png", logo_circle=True, attribution="via Web"), item(9, aumid="", app_name="Tool")],
    )
    first, second = center.property("notifications")
    assert (first["id"], first["appId"], first["title"], first["attribution"]) == (
        4,
        "Contoso.Mail",
        "Message 4",
        "via Web",
    )
    assert first["time"] == SENT.timestamp() * 1000
    assert first["logo"] == QUrl.fromLocalFile(r"C:\Art\logo.png").toString() and first["logoCircle"]
    assert first["icon"].startswith("image://icon/app/") and first["hero"] == ""
    # Windows can't always name the sender, and then there's no icon to ask for
    assert (second["appId"], second["icon"]) == ("", "")
    assert center.property("allowed")


def test_turned_off_access_is_told_apart_from_an_empty_list(events: Events):
    center = NotificationCenter()
    events.emit_event("WindowsNotificationsChanged", None)
    assert center.property("notifications") == [] and not center.property("allowed")


def test_the_actions_reach_the_listener(events: Events):
    center = NotificationCenter()
    mail = item(4)
    events.emit_event("WindowsNotificationsChanged", [mail])
    events.sent.clear()
    center.clearAll()
    center.clearApp("Contoso.Mail")
    center.dismiss(4)
    center.activate(4)
    center.activate(77)
    assert events.sent == [
        ("WindowsNotificationClear", ("",)),
        ("WindowsNotificationClearApp", ("Contoso.Mail",)),
        ("WindowsNotificationRemove", (4,)),
        ("WindowsNotificationActivate", (mail,)),
    ]


def test_do_not_disturb_is_read_after_the_bar_is_up_and_follows_windows(events: Events):
    Dnd.status = "priority"
    center = NotificationCenter()
    assert not center.property("doNotDisturbAvailable")
    wait(10)
    assert center.property("doNotDisturbAvailable") and center.property("doNotDisturb")
    events.emit_event("dnd_status_changed", "disabled")
    assert not center.property("doNotDisturb")
    center.setDoNotDisturb(True)
    assert Dnd.written == ["priority"] and center.property("doNotDisturb")


def test_app_icons_ask_again_once_the_icon_service_loaded_them(events: Events):
    center = NotificationCenter()
    events.emit_event("WindowsNotificationsChanged", [item(4)])
    before = center.property("notifications")[0]["icon"]
    IconService.instance().icons_changed.emit()
    after = center.property("notifications")[0]["icon"]
    assert after != before


def test_a_deleted_widget_stops_listening(events: Events):
    center = NotificationCenter()
    assert all(len(signals) == 1 for signals in events.signals.values())
    sip.delete(center)
    assert all(signals == [] for signals in events.signals.values())


def test_the_widget_stops_listening_when_the_garbage_collector_runs_before_qml_deletes_it(events: Events):
    register_qml_types()
    engine = QQmlEngine()
    component = QQmlComponent(engine)
    component.setData(b"import QtQuick\nimport Yasb\n\nItem {\n    NotificationCenter {}\n}\n", QUrl("center.qml"))
    item = component.create()
    assert item is not None, [error.toString() for error in component.errors()]
    assert all(len(signals) == 1 for signals in events.signals.values())
    # QML lets go of it here and deletes it on the next pass of the event loop
    sip.delete(item)
    gc.collect()
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete.value)
    assert all(signals == [] for signals in events.signals.values())


def test_the_widget_shows_waiting_notifications_and_groups_by_app(events: Events):
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    path = BUILTIN_WIDGETS_DIR / "Notifications" / "Notifications.qml"
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(path)))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [error.toString() for error in component.errors()]
    settings = widget.property("settings")
    settings.setProperty("hideEmpty", True)
    # In a window like on a bar, where Qt keeps the items' visibility up to date
    window = QQuickWindow()
    widget.setParentItem(window.contentItem())
    # Hidden with nothing to show, and taking no space so the bar leaves no gap
    assert not widget.property("shown") and widget.property("implicitWidth") == 0
    settings.setProperty("hideEmpty", False)
    events.emit_event("WindowsNotificationsChanged", [item(4), item(5, aumid="Contoso.Chat", app_name="Chat"), item(6)])
    wait(10)
    dot = widget.findChild(QQuickItem, "dot")
    assert dot is not None and dot.property("visible")
    groups = widget.property("groups")
    groups = groups.toVariant() if hasattr(groups, "toVariant") else groups
    assert [(group["appName"], len(group["items"])) for group in groups] == [("Mail", 2), ("Chat", 1)]
    # Windows can still count toasts the list can't read, which the popup has nothing to show for
    events.emit_event("WindowsNotificationUpdate", 2)
    events.emit_event("WindowsNotificationsChanged", [])
    wait(10)
    assert not dot.property("visible")
    settings.setProperty("hideEmpty", True)
    assert not widget.property("shown") and widget.property("implicitWidth") == 0
    sip.delete(widget)
    sip.delete(window)


def test_notification_body_can_show_all_lines(events: Events):
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    path = BUILTIN_WIDGETS_DIR / "Notifications" / "Notifications.qml"
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(path)))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [error.toString() for error in component.errors()]
    settings = widget.property("settings")
    host = QQuickWindow()
    widget.setParentItem(host.contentItem())

    try:
        assert settings.property("bodyMaxLines") == 4
        host.show()
        message = "\n".join(f"Line {number}" for number in range(1, 13))
        events.emit_event("WindowsNotificationsChanged", [item(4, aumid="", body=message)])
        QMetaObject.invokeMethod(widget, "togglePopup")
        wait(10)

        popup = widget.findChild(QObject, "popup")
        assert popup is not None
        window = QQmlProperty.read(popup, "window")
        assert isinstance(window, QQuickWindow) and window.isVisible()
        content = window.contentItem()
        assert content is not None
        body = find_item(content, "notificationBody")
        assert body is not None
        assert body.property("lineCount") == 4 and body.property("truncated")

        assert settings.setProperty("bodyMaxLines", 0)
        wait(10)
        assert body.property("lineCount") == 12 and not body.property("truncated")

        assert settings.setProperty("bodyMaxLines", 2)
        wait(10)
        assert body.property("lineCount") == 2 and body.property("truncated")
    finally:
        sip.delete(widget)
        sip.delete(host)
