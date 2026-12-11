# pyright: reportPrivateUsage=false

import json
import os
import re
import time
from functools import cache
from pathlib import Path
from typing import Any

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QMessageLogContext, QObject, QtMsgType, QUrl, qInstallMessageHandler
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine, qmlRegisterUncreatableType

from core.addons import operations
from core.addons import settings as addon_settings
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
"""


def test_the_readme_leaves_out_only_what_the_page_shows():
    assert _readme(TEMPLATE, "The weather for your city") == "Shows the weather. Set your city in **config.yaml**."


def test_a_readme_in_another_shape_loses_nothing():
    text = "Intro first\n\n# Weather\n\n```\npip install x\n```\n\nMore text"
    assert _readme(text, "The weather for your city") == text
    # A different description stays, and so does what follows it
    about = _readme(TEMPLATE.replace("The weather for your city", "Other words"), "The weather for your city")
    assert about.startswith("Other words") and "yasbc addons install" in about


def test_an_addon_page_gets_whats_new_only_for_an_update(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch):
    folder = f"{operations.ADDONS_RAW}/widgets/john/weather"
    files = {f"{folder}/README.md": TEMPLATE.encode(), f"{folder}/2/changes.txt": b"- Fixed rain\n"}
    monkeypatch.setattr(operations, "download", files.__getitem__)
    addons = Addons()
    row = {"id": "john.weather", "type": "widget", "description": "The weather for your city", "version": 2, "first": 1}
    addons._addons = [row, {**row, "id": "john.sun", "version": 1}]
    loaded: list[tuple[str, str, str]] = []
    addons.readmeLoaded.connect(lambda *args: loaded.append(args))
    addons.loadReadme("john.weather")
    addons.loadReadme("john.sun")
    for _ in range(100):
        if len(loaded) == 2:
            break
        wait(20)
    addons.wait()
    about = "Shows the weather. Set your city in **config.yaml**."
    assert sorted(loaded) == [("john.sun", "", ""), ("john.weather", about, "- Fixed rain")]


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


def test_the_settings_are_saved_and_a_broken_file_gives_the_defaults(tmp_path: Path, monkeypatch: pytest.MonkeyPatch):
    monkeypatch.setenv("LOCALAPPDATA", str(tmp_path))
    assert addon_settings.load() == addon_settings.Settings(count_installs=True, check_updates=True)
    assert addon_settings.save(addon_settings.Settings(count_installs=False))
    assert addon_settings.load() == addon_settings.Settings(count_installs=False, check_updates=True)
    path = tmp_path / "YASB" / addon_settings.SETTINGS_FILE
    path.write_text('{"count_installs": "no", "check_updates": false, "other": 1}', encoding="utf-8")
    assert addon_settings.load() == addon_settings.Settings(count_installs=True, check_updates=False)
    path.write_text("{ broken", encoding="utf-8")
    assert addon_settings.load() == addon_settings.Settings()


def test_the_window_saves_its_switches(qapp: QGuiApplication, tmp_path: Path, monkeypatch: pytest.MonkeyPatch):
    monkeypatch.setenv("LOCALAPPDATA", str(tmp_path))
    addons = Addons()
    changes: list[bool] = []
    addons.settingsChanged.connect(lambda: changes.append(addons.property("countInstalls")))
    addons.setCountInstalls(False)
    addons.setCheckUpdates(False)
    assert addon_settings.load() == addon_settings.Settings(count_installs=False, check_updates=False, notice_seen=True)

    def cant_save(_settings: addon_settings.Settings) -> bool:
        return False

    monkeypatch.setattr(addon_settings, "save", cant_save)
    addons.setCountInstalls(True)
    assert changes == [False, False, False] and addons.property("countInstalls") is False


def test_the_notice_shows_until_it_is_closed_or_the_setting_is_changed(
    qapp: QGuiApplication, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
):
    monkeypatch.setenv("LOCALAPPDATA", str(tmp_path))
    addons = Addons()
    assert addons.property("showNotice") is True
    addons.closeNotice()
    assert addons.property("showNotice") is False and addon_settings.load().notice_seen
    assert addon_settings.save(addon_settings.Settings())
    addons = Addons()
    addons.setCountInstalls(False)
    addons.setCountInstalls(True)
    assert addons.property("showNotice") is False
    assert addon_settings.save(addon_settings.Settings(count_installs=False))
    assert Addons().property("showNotice") is False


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


def test_how_popular_each_addon_is_comes_in_apart_and_is_empty_without_it(
    qapp: QGuiApplication, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
):
    monkeypatch.setenv("LOCALAPPDATA", str(tmp_path))
    monkeypatch.setattr(operations, "download", _offline)
    addons = Addons()
    found: list[dict[str, int]] = []
    addons.popularChanged.connect(lambda: found.append(addons.property("popular")))
    addons.refresh()
    for _ in range(100):
        if found:
            break
        wait(20)
    assert found == [{}]


def test_the_popularity_copy_is_read_again_after_12_hours_and_kept_while_offline(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
):
    monkeypatch.setenv("LOCALAPPDATA", str(tmp_path))
    downloads: list[str] = []

    def summary(url: str) -> bytes:
        downloads.append(url)
        return json.dumps({"addons": {"john.weather": {"last_7_days": 1, "last_30_days": len(downloads)}}}).encode()

    monkeypatch.setattr(operations, "download", summary)
    assert operations.popularity() == {"john.weather": 1}
    assert operations.popularity() == {"john.weather": 1} and downloads == [operations.SUMMARY_URL]
    saved = tmp_path / "YASB" / operations.SUMMARY_FILE
    old = time.time() - operations.SUMMARY_EVERY - 1
    os.utime(saved, (old, old))
    assert operations.popularity() == {"john.weather": 2}
    os.utime(saved, (old, old))
    monkeypatch.setattr(operations, "download", _offline)
    assert operations.popularity() == {"john.weather": 2}
    saved.unlink()
    with pytest.raises(OSError):
        operations.popularity()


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
        entry: dict[str, Any] = {
            "author": "john",
            "version": 1,
            "first": 1,
            "released": "2026-12-01",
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
        for section in ("widget", "theme", "layout", "config", "help", "installed", "settings", "all"):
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
