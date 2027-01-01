from pathlib import Path
from typing import Any

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine, QQmlProperty
from PyQt6.QtQuick import QQuickItem, QQuickWindow

from core.qml_types import register_qml_types
from core.services.power_menu import session as session_module
from core.services.process import process as process_module
from core.services.user import account
from core.utils.environment import Environment
from core.widget_files import BUILTIN_WIDGETS_DIR
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, renew_singleton, wait


class FakeOperations:
    def __init__(self) -> None:
        self.calls: list[str] = []

    def __getattr__(self, name: str) -> Any:
        return lambda: self.calls.append(name)


@pytest.fixture
def home_env(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch, tmp_path: Path):
    operations = FakeOperations()
    launched: list[tuple[str, str | None, str | None]] = []

    monkeypatch.setattr(session_module, "PowerOperations", lambda: operations)
    monkeypatch.setattr(account, "get_windows_username", lambda: "Ada Lovelace")
    monkeypatch.setattr(account, "get_user_email", lambda: "ada@example.com")
    monkeypatch.setattr(account, "get_account_type", lambda: "Administrator")
    monkeypatch.setattr(account, "get_user_avatar_path", lambda: None)
    monkeypatch.setenv("USERPROFILE", str(tmp_path))
    monkeypatch.setattr(
        process_module,
        "shell_open",
        lambda file, parameters=None, directory=None, **_kwargs: launched.append((file, parameters, directory)),
    )
    return operations, launched, tmp_path


def load_widget() -> tuple[QQuickItem, QQmlEngine, list[str]]:
    register_qml_types()
    renew_singleton(Environment)
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []
    engine.warnings.connect(lambda errors: warnings.extend(e.toString() for e in errors))
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(BUILTIN_WIDGETS_DIR / "Home" / "Home.qml")))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [error.toString() for error in component.errors()]
    settings = widget.property("settings")
    settings.setProperty("popupOpenDuration", 0)
    settings.setProperty("popupCloseDuration", 0)
    return widget, engine, warnings


def popup_root(widget: QQuickItem) -> tuple[object, QQuickItem]:
    popup = widget.findChild(object, "popup")
    assert popup is not None
    window = QQmlProperty.read(popup, "window")
    assert isinstance(window, QQuickWindow)
    content = window.contentItem()
    assert content is not None
    return popup, content


def test_home_popup_shows_user_folders_system_and_power(home_env):
    operations, launched, tmp_path = home_env
    widget, _engine, warnings = load_widget()
    try:
        assert find_item(widget, "icon") is not None
        widget.metaObject().invokeMethod(widget, "openPopup")
        wait(20)
        popup, content = popup_root(widget)
        assert popup.property("visible")

        user_name = find_item(content, "userName")
        user_detail = find_item(content, "userDetail")
        assert user_name is not None and user_name.property("text") == "Ada Lovelace"
        assert user_detail is not None and "ada@example.com" in user_detail.property("text")

        folder_btn = find_item(content, "folder-0")
        assert folder_btn is not None
        folder_btn.metaObject().invokeMethod(folder_btn, "trigger")
        wait(20)
        assert launched == [("explorer.exe", str(tmp_path), None)]
        assert not popup.property("visible")

        widget.metaObject().invokeMethod(widget, "openPopup")
        wait(20)
        system_btn = find_item(content, "system-0")
        assert system_btn is not None
        system_btn.metaObject().invokeMethod(system_btn, "trigger")
        wait(20)
        assert launched[-1][0] == "ms-settings:"

        widget.metaObject().invokeMethod(widget, "openPopup")
        wait(20)
        power_btn = find_item(content, "power-lock")
        assert power_btn is not None
        power_btn.metaObject().invokeMethod(power_btn, "trigger")
        wait(20)
        assert operations.calls == ["lock"]
        assert not popup.property("visible")
        assert not warnings
    finally:
        sip.delete(widget)


def test_home_respects_show_user_and_label(home_env):
    _operations, _launched, _tmp_path = home_env
    widget, _engine, warnings = load_widget()
    try:
        settings = widget.property("settings")
        settings.setProperty("label", "Start")
        settings.setProperty("showUser", False)
        label = find_item(widget, "label")
        assert label is not None and label.property("text") == "Start"
        widget.metaObject().invokeMethod(widget, "openPopup")
        wait(20)
        _popup, content = popup_root(widget)
        user_header = find_item(content, "userHeader")
        assert user_header is not None and not QQmlProperty.read(user_header, "visible")
        assert not warnings
    finally:
        sip.delete(widget)


def test_home_handles_null_folders_without_warnings(home_env):
    _operations, launched, _tmp_path = home_env
    widget, _engine, warnings = load_widget()
    try:
        settings = widget.property("settings")
        settings.setProperty("showUser", False)
        settings.setProperty("folders", None)
        widget.metaObject().invokeMethod(widget, "openPopup")
        wait(20)
        _popup, content = popup_root(widget)
        user_name = find_item(content, "userName")
        assert user_name is not None and user_name.property("text") == ""
        assert launched == []
        assert not warnings
    finally:
        sip.delete(widget)
