"""Tests for Batch 2 community QML widgets and ClipboardService."""

from __future__ import annotations

from functools import cache
from pathlib import Path
from typing import Any

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QJSValue, QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem

from core.qml_types import register_qml_types
from core.services.community.system_utils import ClipboardService
from tests.support.bar import create_with_bar
from tests.support.qt import find_item

WIDGETS_DIR = Path(__file__).resolve().parents[2] / "src" / "core" / "qml" / "Yasb" / "Widgets"
BATCH_2_WIDGETS = ("QuickCalculator", "TimeTracker", "Dropshelf", "Scratchpad", "ClipboardHistory")


@cache
def _register_qml() -> None:
    register_qml_types()


def _load_widget(name: str, engine: QQmlEngine, tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> QQuickItem:
    monkeypatch.setenv("LOCALAPPDATA", str(tmp_path / "localappdata"))
    qml_file = WIDGETS_DIR / name / f"{name}.qml"
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(qml_file)))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), f"{name} failed: {[e.toString() for e in component.errors()]}"
    return widget


def _to_py(value: Any) -> Any:
    return value.toVariant() if isinstance(value, QJSValue) else value


@pytest.mark.parametrize("widget_name", BATCH_2_WIDGETS)
def test_batch2_widgets_load_with_bar(
    widget_name: str,
    qml_engine: QQmlEngine,
    tmp_path: Path,
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    widget = _load_widget(widget_name, qml_engine, tmp_path, monkeypatch)
    assert find_item(widget, "icon") is not None
    assert find_item(widget, "label") is not None
    sip.delete(widget)


def test_quick_calculator_parser_and_no_eval(
    qml_engine: QQmlEngine,
    tmp_path: Path,
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    src = (WIDGETS_DIR / "QuickCalculator" / "QuickCalculator.qml").read_text(encoding="utf-8")
    assert "eval(" not in src

    widget = _load_widget("QuickCalculator", qml_engine, tmp_path, monkeypatch)
    assert widget.evaluate("2 + 3 * 4") == "14"
    assert widget.evaluate("(1 + 2)^3") == "27"
    assert widget.evaluate("sqrt(16)") == "4"
    assert widget.evaluate("sin(30)") == "0.5"
    assert widget.evaluate("cos(0)") == "1"
    assert widget.evaluate("abs(-7.5)") == "7.5"
    assert widget.evaluate("log(100)") == "2"
    assert widget.evaluate("ln(e)") == "1"
    assert widget.evaluate("10 % 3") == "1"
    assert widget.evaluate("1 / 0") == ""

    widget.commitExpression("6 * 7")
    assert widget.property("lastResult") == "42"
    history = _to_py(widget.property("history"))
    assert len(history) == 1
    assert history[0]["expr"] == "6 * 7"
    assert history[0]["result"] == "42"

    widget.clearHistory()
    assert len(_to_py(widget.property("history"))) == 0
    sip.delete(widget)


def test_time_tracker_start_stop_and_session(
    qml_engine: QQmlEngine,
    tmp_path: Path,
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    widget = _load_widget("TimeTracker", qml_engine, tmp_path, monkeypatch)
    timer = widget.findChild(object, "sessionTimer")
    assert timer is not None
    assert widget.property("running") is False
    assert timer.property("running") is False

    widget.start()
    assert widget.property("running") is True
    assert timer.property("running") is True

    widget.setProperty("elapsedSeconds", 125)
    widget.stop()
    assert widget.property("running") is False
    assert timer.property("running") is False
    assert widget.property("elapsedSeconds") == 0
    sessions = _to_py(widget.property("sessions"))
    assert len(sessions) == 1
    assert sessions[0]["seconds"] == 125
    assert sessions[0]["project"] == "General"
    sip.delete(widget)


def test_dropshelf_add_remove_clear(
    qml_engine: QQmlEngine,
    tmp_path: Path,
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    widget = _load_widget("Dropshelf", qml_engine, tmp_path, monkeypatch)
    assert len(_to_py(widget.property("items"))) == 0

    widget.addItem("https://example.com/docs")
    widget.addItem("C:\\Users\\demo\\report.pdf")
    widget.addItem("https://example.com/docs")  # dedup, moves to front
    items = _to_py(widget.property("items"))
    assert len(items) == 2
    assert items[0]["isUrl"] is True
    assert items[1]["label"] == "report.pdf"

    widget.removeItem(0)
    items = _to_py(widget.property("items"))
    assert len(items) == 1
    assert items[0]["label"] == "report.pdf"

    widget.clearItems()
    assert len(_to_py(widget.property("items"))) == 0
    sip.delete(widget)


def test_scratchpad_lazy_loader_and_tabs(
    qml_engine: QQmlEngine,
    tmp_path: Path,
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    widget = _load_widget("Scratchpad", qml_engine, tmp_path, monkeypatch)
    popup = widget.findChild(object, "popup")
    assert popup is not None
    loader = popup.findChild(QQuickItem, "editorLoader")
    if loader is None and callable(getattr(popup, "contentItem", None)):
        loader = find_item(popup.contentItem(), "editorLoader")
    assert loader is not None
    assert loader.property("active") is False

    assert len(_to_py(widget.property("tabs"))) == 1
    widget.addTab("Snippets")
    assert len(_to_py(widget.property("tabs"))) == 2
    assert widget.property("currentTab") == 1

    widget.setTabText(1, "hello world")
    assert _to_py(widget.property("tabs"))[1]["text"] == "hello world"

    widget.removeTab(1)
    assert len(_to_py(widget.property("tabs"))) == 1
    assert widget.property("currentTab") == 0
    sip.delete(widget)


def test_clipboard_service_dedup_pin_and_masking(qapp: QGuiApplication) -> None:
    svc = ClipboardService()
    svc.maxItems = 2
    svc.ignoreDuplicates = True
    svc.maskSensitive = True

    svc.recordText("alpha")
    svc.recordText("beta")
    svc.recordText("alpha")  # deduped and promoted to index 0
    assert len(svc.items) == 2
    assert svc.items[0]["text"] == "alpha"

    svc.togglePin(0)
    assert svc.items[0]["pinned"] is True

    svc.recordText("ghp_1234567890abcdefghij123456")
    assert svc.items[0]["preview"] == "[masked secret]"
    assert any(item["text"] == "alpha" and item["pinned"] for item in svc.items)

    svc.clearUnpinned()
    assert len(svc.items) == 1
    assert svc.items[0]["text"] == "alpha"
    sip.delete(svc)
