import sys
from collections.abc import Callable
from typing import Any

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem

from core.qml_types import register_qml_types
from core.services.process import process as process_module
from core.widget_files import BUILTIN_WIDGETS_DIR
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait

PYTHON = sys.executable


def until(condition: Callable[[], Any], timeout_ms: int = 5000) -> None:
    for _ in range(timeout_ms // 10):
        if condition():
            return
        wait(10)
    assert condition()


def load_custom() -> tuple[QQuickItem, QQmlEngine, list[str]]:
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []
    engine.warnings.connect(lambda errors: warnings.extend(e.toString() for e in errors))
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(BUILTIN_WIDGETS_DIR / "Custom" / "Custom.qml")))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [error.toString() for error in component.errors()]
    return widget, engine, warnings


def test_custom_text_json_truncation_and_toggle(qapp: QGuiApplication):
    widget, _engine, warnings = load_custom()
    try:
        settings = widget.property("settings")
        settings.setProperty("runOnce", False)
        settings.setProperty("command", [PYTHON, "-c", 'print(\'{"status": "ok", "count": 42}\')'])
        settings.setProperty("format", "json")
        settings.setProperty("label", "S:{data.status} N:{data.count}")
        settings.setProperty("alternateLabel", "RAW:{text}")
        settings.setProperty("tooltipLabel", "Tip:{data.status}")

        widget.metaObject().invokeMethod(widget, "run")
        label = find_item(widget, "label")
        assert label is not None
        until(lambda: label.property("text") == "S:ok N:42")
        assert widget.property("tooltipText") == "Tip:ok"

        widget.metaObject().invokeMethod(widget, "toggleLabel")
        assert label.property("text") == 'RAW:{"status": "ok", "count": 42}'

        settings.setProperty("maxLength", 8)
        settings.setProperty("ellipsis", "...")
        assert label.property("text") == 'RAW:{"st...'
        assert not warnings
    finally:
        sip.delete(widget)


def test_custom_hide_empty_and_click_exec(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch):
    opened: list[tuple[str, str | None]] = []
    monkeypatch.setattr(
        process_module,
        "shell_open",
        lambda file, parameters=None, **_kwargs: opened.append((file, parameters)),
    )

    widget, _engine, warnings = load_custom()
    try:
        settings = widget.property("settings")
        settings.setProperty("runOnce", False)
        settings.setProperty("hideEmpty", True)
        settings.setProperty("label", "{text}")
        settings.setProperty("clickCommand", "notepad.exe notes.txt")
        assert not widget.property("shown")

        settings.setProperty("command", [PYTHON, "-c", "print('hello')"])
        widget.metaObject().invokeMethod(widget, "run")
        until(lambda: widget.property("shown"))
        label = find_item(widget, "label")
        assert label is not None and label.property("text") == "hello"

        widget.metaObject().invokeMethod(widget, "exec")
        assert opened == [("notepad.exe", "notes.txt")]
        assert not warnings
    finally:
        sip.delete(widget)


def test_custom_quoted_keys_prototype_guard_and_empty_click_command(
    qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch
):
    opened: list[tuple[str, str | None]] = []
    monkeypatch.setattr(
        process_module,
        "shell_open",
        lambda file, parameters=None, **_kwargs: opened.append((file, parameters)),
    )

    widget, _engine, warnings = load_custom()
    try:
        settings = widget.property("settings")
        settings.setProperty("runOnce", False)
        settings.setProperty("command", [PYTHON, "-c", 'print(\'{"foo-bar": "ok"}\')'])
        settings.setProperty("format", "json")
        settings.setProperty("label", '{data["foo-bar"]}|{data.constructor}')
        settings.setProperty("clickCommand", [])

        widget.metaObject().invokeMethod(widget, "run")
        label = find_item(widget, "label")
        assert label is not None
        until(lambda: label.property("text") == "ok|")

        widget.metaObject().invokeMethod(widget, "exec")
        assert opened == []
        assert not warnings
    finally:
        sip.delete(widget)
