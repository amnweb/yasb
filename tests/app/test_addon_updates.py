# pyright: reportPrivateUsage=false

import json
import threading
import time
from pathlib import Path
from typing import Any
from unittest.mock import Mock

import pytest
from PyQt6.QtGui import QGuiApplication

from core.addons import operations
from core.addons import settings as addon_settings
from core.app import addon_updates
from core.app.addon_updates import ADDONS_TOAST_ACTION, AddonUpdateChecker, Update, find_updates, message
from core.app.windows import toast
from tests.support.qt import wait


@pytest.fixture
def app_data(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> Path:
    monkeypatch.setenv("LOCALAPPDATA", str(tmp_path))
    return tmp_path / "YASB"


@pytest.fixture
def toasts(monkeypatch: pytest.MonkeyPatch) -> list[dict[str, Any]]:
    shown: list[dict[str, Any]] = []

    class Notifier:
        def show(self, **toast: Any) -> None:
            shown.append(toast)

    monkeypatch.setattr(addon_updates, "ToastNotifier", Notifier)
    return shown


def test_the_message_names_one_two_three_or_two_and_how_many_more():
    def names(count: int) -> list[Update]:
        return [
            (f"a.{index}", name, 2) for index, name in enumerate(["Notes", "Clock", "Todo", "Orbit", "Media"][:count])
        ]

    assert message(names(1)) == ("Addon update available", "Version 2 of Notes is ready to install.")
    assert message(names(2)) == ("2 addon updates available", "Notes and Clock have updates ready to install.")
    assert message(names(3)) == ("3 addon updates available", "Notes, Clock and Todo have updates ready to install.")
    assert message(names(5)) == ("5 addon updates available", "Notes, Clock and 3 more have updates ready to install.")


def test_only_what_has_a_newer_version_is_found(tmp_path: Path, monkeypatch: pytest.MonkeyPatch):
    folders = {name: tmp_path / name for name in ("a.note", "a.clock", "a.todo", "a.mine")}
    newer: dict[str, int | str | Exception] = {"a.note": 3, "a.clock": "up to date", "a.todo": OSError("offline")}
    monkeypatch.setattr(operations, "installed", lambda: [(name, "widget", folder) for name, folder in folders.items()])

    def manifest(folder: Path) -> dict[str, Any] | None:
        return None if folder.name == "a.mine" else {"title": folder.name.upper()}

    monkeypatch.setattr(operations, "read_manifest", manifest)

    def check(folder: Path, _data: dict[str, Any]) -> int | str:
        found = newer[folder.name]
        if isinstance(found, Exception):
            raise found
        return found

    monkeypatch.setattr(operations, "newer", check)

    def index(_url: str) -> bytes:
        return b'{"addons": []}'

    monkeypatch.setattr(operations, "download", index)
    assert find_updates() == [("a.note", "A.NOTE", 3)]
    operations.forget_index()


def test_an_index_that_cant_be_read_skips_the_check_and_keeps_what_was_told(
    qapp: QGuiApplication, app_data: Path, toasts: list[dict[str, Any]], monkeypatch: pytest.MonkeyPatch
):
    def offline(_url: str) -> bytes:
        raise OSError("offline")

    checked: list[Path] = []

    def check(folder: Path, _data: dict[str, Any]) -> int:
        checked.append(folder)
        return 2

    monkeypatch.setattr(operations, "download", offline)
    monkeypatch.setattr(operations, "installed", lambda: [("a.note", "widget", app_data / "a.note")])
    monkeypatch.setattr(operations, "newer", check)
    state = app_data / addon_updates.STATE_FILE
    state.parent.mkdir(parents=True)
    state.write_text(json.dumps({"checked": 1.0, "told": {"a.note": 2}}), encoding="utf-8")
    checker = AddonUpdateChecker()
    checker._checking = True
    checker._run()
    assert not checker._checking and not toasts and not checked
    assert json.loads(state.read_text(encoding="utf-8")) == {"checked": 1.0, "told": {"a.note": 2}}
    operations.forget_index()
    checker.deleteLater()


def test_each_update_is_told_once(qapp: QGuiApplication, app_data: Path, toasts: list[dict[str, Any]]):
    checker = AddonUpdateChecker()
    checker._tell([("a.note", "Notes", 2)])
    assert [(toast["title"], toast["action"]) for toast in toasts] == [("Addon update available", ADDONS_TOAST_ACTION)]
    checker._tell([("a.note", "Notes", 2)])
    assert len(toasts) == 1
    checker._tell([("a.note", "Notes", 3), ("a.clock", "Clock", 1)])
    assert len(toasts) == 2 and toasts[1]["title"] == "2 addon updates available"
    checker._tell([("a.clock", "Clock", 1)])
    checker._tell([("a.clock", "Clock", 1), ("a.note", "Notes", 3)])
    assert len(toasts) == 3
    checker.deleteLater()


def test_a_click_opens_the_installed_addons(qapp: QGuiApplication, tmp_path: Path, monkeypatch: pytest.MonkeyPatch):
    program = tmp_path / "yasb_addons.exe"
    program.touch()
    monkeypatch.setattr(addon_updates, "ADDONS_EXE_PATH", str(program))
    monkeypatch.setattr(addon_updates, "shell_open", opened := Mock())
    monkeypatch.setattr(toast, "_actions", {})
    checker = AddonUpdateChecker()
    toast._actions[ADDONS_TOAST_ACTION]()
    opened.assert_called_once_with(str(program), parameters="--installed")
    checker.deleteLater()


def test_a_failed_check_tells_nothing_and_checks_again_next_time(
    qapp: QGuiApplication, app_data: Path, toasts: list[dict[str, Any]]
):
    checker = AddonUpdateChecker()
    checker._checking = True
    checker._tell(None)
    assert not toasts and not checker._checking
    assert not (app_data / addon_updates.STATE_FILE).exists()
    checker.deleteLater()


def test_it_checks_only_when_the_setting_is_on_and_not_just_after_a_check(
    qapp: QGuiApplication, app_data: Path, monkeypatch: pytest.MonkeyPatch
):
    started: list[bool] = []

    def find() -> list[Update]:
        started.append(True)
        return []

    monkeypatch.setattr(addon_updates, "find_updates", find)
    checker = AddonUpdateChecker()
    addon_settings.save(addon_settings.Settings(check_updates=False))
    checker.check()
    addon_settings.save(addon_settings.Settings())
    (app_data / addon_updates.STATE_FILE).write_text(json.dumps({"checked": time.time() - 60}), encoding="utf-8")
    checker.check()
    assert not checker._checking and not started
    (app_data / addon_updates.STATE_FILE).write_text(json.dumps({"checked": time.time() - 3600}), encoding="utf-8")
    checker.check()
    for thread in threading.enumerate():
        if thread.name == "AddonUpdateCheck":
            thread.join()
    for _ in range(50):
        if not checker._checking:
            break
        wait(20)
    assert started == [True] and not checker._checking
    checker.deleteLater()
