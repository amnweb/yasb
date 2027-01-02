# pyright: reportPrivateUsage=false

from pathlib import Path
from typing import Any

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QPointF, QSizeF, Qt, QUrl
from PyQt6.QtGui import QGuiApplication, QImage
from PyQt6.QtQml import QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem, QQuickWindow
from PyQt6.QtTest import QTest

from core.qml_types import register_qml_types
from core.services.process import process as process_module
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait

QML_FILE = (
    Path(__file__).resolve().parents[2]
    / "src"
    / "core"
    / "qml"
    / "Yasb"
    / "Widgets"
    / "Applications"
    / "Applications.qml"
)


def _find_items(parent: QQuickItem, name: str) -> list[QQuickItem]:
    found: list[QQuickItem] = []
    for child in parent.childItems():
        if child.objectName() == name:
            found.append(child)
        found.extend(_find_items(child, name))
    return found


def test_applications_qml_renders_and_launches(
    qapp: QGuiApplication, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    launched: list[tuple[str, str | None, str | None]] = []

    def fake_shell_open(
        file: str,
        verb: str = "open",
        parameters: str | None = None,
        directory: str | None = None,
        show_cmd: int = 1,
    ) -> None:
        launched.append((file, parameters, directory))

    monkeypatch.setattr(process_module, "shell_open", fake_shell_open)

    icon_file = tmp_path / "app.png"
    img = QImage(16, 16, QImage.Format.Format_ARGB32)
    img.fill(Qt.GlobalColor.blue)
    assert img.save(str(icon_file), "PNG")

    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []
    engine.warnings.connect(lambda errs: warnings.extend(e.toString() for e in errs))

    component = QQmlComponent(engine, QUrl.fromLocalFile(str(QML_FILE)))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [e.toString() for e in component.errors()]

    settings = widget.property("settings")
    apps: list[dict[str, Any]] = [
        {"icon": "\ue70f", "label": "Editor", "command": "notepad.exe notes.txt"},
        {"icon": str(icon_file), "label": "Terminal", "command": '"wt.exe" -p PowerShell'},
        {"icon": "\ue756", "label": "Script", "command": ["python.exe", "-V"]},
    ]
    settings.setProperty("apps", apps)
    wait(20)

    buttons = _find_items(widget, "appButton")
    assert len(buttons) == 3

    labels = _find_items(widget, "appLabel")
    assert [item.property("text") for item in labels] == ["Editor", "Terminal", "Script"]

    window = QQuickWindow()
    window.resize(400, 50)
    widget.setParentItem(window.contentItem())
    widget.setSize(QSizeF(widget.implicitWidth(), 32))
    window.show()
    wait(20)

    for btn in buttons:
        center = btn.mapToScene(QPointF(btn.width() / 2, btn.height() / 2)).toPoint()
        QTest.mouseClick(window, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, center)
        wait(10)

    assert launched == [
        ("notepad.exe", "notes.txt", None),
        ("wt.exe", "-p PowerShell", None),
        ("python.exe", "-V", None),
    ]
    assert find_item(widget, "appImage") is not None
    assert not warnings
    sip.delete(window)
    sip.delete(widget)
