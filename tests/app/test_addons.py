# pyright: reportPrivateUsage=false

import json
import re
from functools import cache
from pathlib import Path
from typing import Any

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QMessageLogContext, QObject, QtMsgType, QUrl, qInstallMessageHandler
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine, qmlRegisterUncreatableType

from core.addons import operations
from core.addons.window import Addons, _installed_row, _readme
from core.qml_types import register_qml_types
from settings import QML_IMPORT_PATH
from tests.support.qt import wait

# As yasb-addons' process-addon.py writes it
TEMPLATE = """# Weather

The weather for your city

```
yasbc addons install john.weather
```

Shows the weather. Set your city in **config.yaml**.

<!-- changes -->
## Changes

### Version 2 (2026-11-25)

Fixed rain

### Version 1 (2026-11-23)

Initial release
"""


def test_the_readme_leaves_out_only_what_the_page_shows():
    about, changes = _readme(TEMPLATE, "The weather for your city")
    assert about == "Shows the weather. Set your city in **config.yaml**."
    assert changes.startswith("### Version 2 (2026-11-25)") and changes.endswith("Initial release")


def test_a_readme_in_another_shape_loses_nothing():
    text = "Intro first\n\n# Weather\n\n```\npip install x\n```\n\nMore text"
    assert _readme(text, "The weather for your city") == (text, "")
    # A different description stays, and so does what follows it
    about, _ = _readme(TEMPLATE.replace("The weather for your city", "Other words"), "The weather for your city")
    assert about.startswith("Other words") and "yasbc addons install" in about


@pytest.mark.parametrize(
    "why", [f"{operations.DISABLED}: Breaks the bar", f"v2 is {operations.DISABLED}: Breaks the bar"]
)
def test_a_disabled_addon_or_version_shows_why_as_a_warning(tmp_path: Path, monkeypatch: pytest.MonkeyPatch, why: str):
    (tmp_path / "manifest.json").write_text(json.dumps({"id": "john.dark", "version": 2}), encoding="utf-8")

    def newer(_folder: Path, _data: dict[str, Any]) -> str:
        return why

    monkeypatch.setattr(operations, "newer", newer)
    row = _installed_row("john.dark", "theme", tmp_path)
    assert (row["update"], row["note"], row["problem"]) == (0, "disabled", why)


def test_a_config_installs_alone(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch):
    addons = Addons()

    def never_run(_work: object, _failed: object, writes: bool = False) -> None:
        """The jobs stay busy."""

    monkeypatch.setattr(addons, "_run", never_run)
    refused: list[str] = []

    def refuse(title: str, _message: str) -> None:
        refused.append(title)

    addons.messageRequested.connect(refuse)
    addons._work_on("john.weather", "widget", "", lambda: "")
    addons._work_on("john.frame", "config", "", lambda: "")
    assert addons.property("busy") == ["john.weather"] and len(refused) == 1
    addons._worked("john.weather", "", "", [])
    addons._work_on("john.frame", "config", "", lambda: "")
    addons._work_on("john.clock", "widget", "", lambda: "")
    assert addons.property("busy") == ["john.frame"] and addons.property("configBusy") and len(refused) == 2


def test_a_link_with_an_id_the_addons_repository_has_is_refused(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch):
    manifest = {"id": "someone.note", "type": "widget", "title": "Note", "description": "A note", "version": 1}
    files = {
        "https://raw.githubusercontent.com/someone/note/HEAD/manifest.json": json.dumps(manifest).encode(),
        f"{operations.ADDONS_RAW}/index.json": json.dumps({"addons": [{"id": "someone.note"}]}).encode(),
    }
    monkeypatch.setattr(operations, "download", files.__getitem__)
    operations.addons_index.cache_clear()
    addons = Addons()
    checked: list[dict[str, Any]] = []
    addons.linkChecked.connect(checked.append)
    addons.checkLink("https://github.com/someone/note")
    for _ in range(100):
        if checked:
            break
        wait(20)
    addons.wait()
    operations.addons_index.cache_clear()
    assert len(checked) == 1
    assert checked[0]["error"].startswith("Someone.note is already an addon in")


@cache
def _register_addons_type() -> None:
    qmlRegisterUncreatableType(Addons, "Yasb", 1, 0, "Addons is created by the Addons window", "Addons")


def _offline(_url: str) -> bytes:
    raise OSError("offline")


def _class_name(item: QObject) -> str:
    meta = item.metaObject()
    return (meta.className() if meta is not None else "") or ""


def test_the_addons_window_loads_every_page(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch):
    register_qml_types()
    _register_addons_type()
    # An addon's page asks for its README, which must not go to the network
    monkeypatch.setattr(operations, "download", _offline)
    # What a page's binding or script gets wrong is only logged, so the messages are collected
    errors: list[str] = []

    def collect(_kind: QtMsgType, _context: QMessageLogContext, message: str | None) -> None:
        if message and re.search(
            r"TypeError|ReferenceError|SyntaxError|Unable to assign|Cannot assign|is not a function", message
        ):
            errors.append(message)

    previous = qInstallMessageHandler(collect)
    try:
        engine = QQmlEngine()
        engine.addImportPath(QML_IMPORT_PATH)
        path = Path(QML_IMPORT_PATH, "Yasb", "Addons", "AddonsWindow.qml")
        component = QQmlComponent(engine, QUrl.fromLocalFile(str(path)))
        addons = Addons()
        window = component.createWithInitialProperties({"addons": addons})
        assert window is not None, [error.toString() for error in component.errors()]
        addons.setParent(window)
        entry = {
            "author": "john",
            "version": 1,
            "released": "2026-12-01",
            "versions": [1],
            "cover": "",
            "previews": [],
            "authorUrl": "",
            "pageUrl": "",
            "description": "An addon",
        }
        addons._addons = [
            {**entry, "id": f"john.{kind}", "type": kind, "title": kind.title()}
            for kind in ("widget", "theme", "layout", "config")
        ]
        addons._installed = [
            {
                "id": "john.widget",
                "type": "widget",
                "title": "Widget",
                "version": 1,
                "source": "yasb-addons",
                "external": False,
                "update": 2,
                "note": "",
                "problem": "",
                "folder": "",
            }
        ]
        addons._state = "ready"
        addons.listsChanged.emit()
        addons.stateChanged.emit()
        state = next(child for child in window.findChildren(QObject) if _class_name(child).startswith("AddonsState"))
        for section in ("widget", "theme", "layout", "config", "help", "installed", "all"):
            state.setProperty("section", section)
            wait(20)
        readme: list[tuple[Any, ...]] = []
        addons.readmeLoaded.connect(lambda *args: readme.append(args))
        state.setProperty("shown", addons._addons[0])
        # Its thread has finished with the window once it answers
        for _ in range(100):
            if readme:
                break
            wait(20)
        assert readme
    finally:
        qInstallMessageHandler(previous)
    window.deleteLater()
    wait(0)
    sip.delete(engine)
    assert errors == []
