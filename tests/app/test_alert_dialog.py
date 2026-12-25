# pyright: reportPrivateUsage=false

from functools import partial
from types import SimpleNamespace

import pytest
from PyQt6.QtCore import QPointF, Qt
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQuick import QQuickItem, QQuickWindow
from PyQt6.QtTest import QTest

from core.app.windows import alert_dialog
from tests.support.qt import wait


def ignore(_: object) -> None:
    pass


@pytest.fixture(autouse=True)
def quiet(monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(alert_dialog, "user32", SimpleNamespace(MessageBeep=ignore))


def test_an_alert_raised_during_work_shows_once_the_work_is_done(qapp: QGuiApplication):
    alert_dialog.show_alert("Failed to load the bar file", "Showing the built-in bar")
    # Like a bar that keeps loading after it reported the error
    assert not alert_dialog._alerts
    wait(10)
    [dialog] = alert_dialog._alerts
    assert dialog.isVisible() and dialog.property("heading") == "Failed to load the bar file"
    alert_dialog.close_alerts()
    assert not alert_dialog._alerts


def _button(item: QQuickItem, text: str) -> QQuickItem | None:
    if item.property("text") == text and item.property("highlighted") is not None:
        return item
    return next((found for child in item.childItems() if (found := _button(child, text))), None)


@pytest.mark.parametrize("details", ["", "line 1"])
def test_ok_is_the_main_button_and_closes_the_alert(qapp: QGuiApplication, details: str):
    closed: list[bool] = []
    alert_dialog.show_alert("Failed", "It failed", details, partial(closed.append, True))
    wait(50)
    [dialog] = alert_dialog._alerts
    assert isinstance(dialog, QQuickWindow)
    content = dialog.contentItem()
    assert content is not None
    ok = _button(content, "OK")
    assert ok is not None and ok.property("highlighted")
    assert (_button(content, "Show details") is not None) == (details != "")
    at = ok.mapToScene(QPointF(ok.width() / 2, ok.height() / 2)).toPoint()
    QTest.mouseClick(dialog, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, at)  # pyright: ignore[reportCallIssue, reportArgumentType]
    wait(400)
    assert closed == [True] and not alert_dialog._alerts
