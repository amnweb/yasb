import hashlib
import io
import json
import os
import re
import sys
import threading
import zipfile
from collections.abc import Iterator
from email.message import Message
from http.client import IncompleteRead
from pathlib import Path
from typing import Any
from unittest.mock import Mock
from urllib.error import HTTPError, URLError

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QByteArray, QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine, QQmlError

from core import widget_files
from core.addons import operations
from core.addons import settings as addon_settings
from core.addons.operations import ADDONS_RAW
from core.addons.settings_copy import settings_copy
from core.bar.revisions import Revisions
from core.cli.addons import CLIAddonsHandler, builtin_widgets
from core.qml_types import register_qml_types
from core.theme_files import config_qml_file, load_theme
from settings import QML_IMPORT_PATH, YASB_ADDONS, YASB_ADDONS_MIRROR

DOWNLOAD = operations.download
WIDGET = """pragma ComponentBehavior: Bound

import QtQuick
import Yasb.Themes

Item {
    id: thing

    component PopupIcons: QtObject {
        property string pin
    }

    component Settings: QtObject {
        required property Theme theme

        // Shown on the bar, such as "{value}"
        property string label: "{value} }"
        property string title: label
        property var devices: ({
            phone: "a",
            mouse: "b"
        })
        property font font
        property font popupFont
        popupFont.pixelSize: 13
        readonly property PopupIcons popupIcons: PopupIcons {
            pin: "P"
        }
    }

    required property Item bar
}
"""

# A line of a copy's settings block: an option with its value, a group's start, or a group's option
_SETTING = re.compile(r"^ {8}([\w.]+): (.*)$")
_GROUP = re.compile(r"^ {8}(\w+) \{$")
_IN_GROUP = re.compile(r"^ {12}(\w+): (.*)$")


def _builtin_text(widget: str) -> str:
    return (widget_files.BUILTIN_WIDGETS_DIR / widget / f"{widget}.qml").read_text(encoding="utf-8")


WITH_SETTINGS = [widget for widget in builtin_widgets() if settings_copy(widget, _builtin_text(widget)) is not None]


@pytest.fixture
def user_widgets(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> Path:
    monkeypatch.setattr(widget_files, "USER_WIDGETS_DIR", tmp_path)
    monkeypatch.setattr(operations, "DEFAULT_CONFIG_DIRECTORY", str(tmp_path))
    return tmp_path


@pytest.fixture(autouse=True)
def notice_seen(tmp_path_factory: pytest.TempPathFactory, monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setenv("LOCALAPPDATA", str(tmp_path_factory.mktemp("local")))
    assert addon_settings.save(addon_settings.Settings(notice_seen=True))
    monkeypatch.setattr(operations, "download", _Repository().download)
    operations.forget_index()


@pytest.fixture
def counted(monkeypatch: pytest.MonkeyPatch) -> list[tuple[str, dict[str, Any]]]:
    sent: list[tuple[str, dict[str, Any]]] = []

    def post(url: str, body: bytes) -> None:
        sent.append((url, json.loads(body)))

    monkeypatch.setattr(operations, "post", post)
    return sent


def _counted(counted: list[tuple[str, dict[str, Any]]]) -> list[dict[str, Any]]:
    for thread in threading.enumerate():
        if thread.name == "AddonsInstallCount":
            thread.join()
    assert all(url == operations.INSTALLS_URL for url, _ in counted)
    found = [body for _, body in counted]
    counted.clear()
    return found


class _Repository(dict[str, bytes]):
    def download(self, url: str) -> bytes:
        if url not in self:
            raise operations.DownloadError("the server answered 404 Not Found", 404)
        return self[url]


@pytest.fixture
def repository(
    monkeypatch: pytest.MonkeyPatch, counted: list[tuple[str, dict[str, Any]]]
) -> Iterator[dict[str, bytes]]:
    """The addons repository's files by URL."""
    files = _Repository()
    monkeypatch.setattr(operations, "download", files.download)
    operations.forget_index()
    yield files
    operations.forget_index()


def _publish(repository: dict[str, bytes], addon_id: str, kind: str, *versions: int) -> None:
    """Puts each version of the addon in the repository, and index.json listing them."""
    login, name = addon_id.split(".")
    entries: list[dict[str, int | str]] = []
    for version in versions:
        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, "w") as archive:
            archive.writestr(f"{name.capitalize()}.qml", f"// v{version}\n")
            archive.writestr("manifest.json", json.dumps({"id": addon_id, "version": version}))
        data = buffer.getvalue()
        repository[f"{ADDONS_RAW}/{kind}s/{login}/{name}/{version}/{name}.zip"] = data
        entries.append(
            {"version": version, "released": f"2026-01-{version:02d}", "sha256": hashlib.sha256(data).hexdigest()}
        )
    entry = {"id": addon_id, "type": kind, "author": login, "title": name, "description": f"A {kind}"}
    index = {"addons": [{**entry, "versions": entries}]}
    repository[f"{ADDONS_RAW}/index.json"] = json.dumps(index).encode()
    operations.forget_index()


@pytest.fixture
def engine(qapp: QGuiApplication) -> Iterator[QQmlEngine]:
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    yield engine
    sip.delete(engine)


def _settings(copy: str) -> list[tuple[str, str]]:
    """Each setting of a copy, a group's as group.name, with a value over several lines joined."""
    found: list[tuple[str, list[str]]] = []
    group = ""
    for line in copy.splitlines():
        if group and line == "        }":
            group = ""
        elif group and (match := _IN_GROUP.match(line)):
            found.append((f"{group}.{match[1]}", [match[2]]))
        elif match := _GROUP.match(line):
            group = match[1]
        elif match := _SETTING.match(line):
            found.append((match[1], [match[2]]))
        elif line.startswith("        ") and not line.strip().startswith("//") and found:
            found[-1][1].append(line.strip())
    return [(name, "\n".join(parts)) for name, parts in found]


def test_a_settings_copy_sets_every_setting():
    copy = settings_copy("Thing", WIDGET)
    assert copy is not None
    assert copy.startswith("import Yasb.Widgets\n\n")
    assert "Thing {\n    settings {\n" in copy and copy.endswith("    }\n}\n")
    for line in [
        '        // Shown on the bar, such as "{value}"',
        '        label: "{value} }"',
        "        title: settings.label",
        "        devices: ({",
        '            mouse: "b"',
        "        })",
        "        popupFont.pixelSize: 13",
        "        popupIcons {",
        '            pin: "P"',
    ]:
        assert line in copy.splitlines()
    # The font with no value keeps its default, so the copy leaves it out
    assert "theme" not in copy and not any(line.strip().startswith("font") for line in copy.splitlines())
    assert settings_copy("Thing", "import QtQuick\n\nItem {}\n") is None


@pytest.mark.parametrize("widget", WITH_SETTINGS)
def test_every_settings_copy_works_with_only_its_one_import(engine: QQmlEngine, tmp_path: Path, widget: str):
    copy = settings_copy(widget, _builtin_text(widget))
    assert copy is not None
    # The copy compiles as it's written
    path = tmp_path / widget / f"{widget}.qml"
    path.parent.mkdir()
    path.write_text(copy, encoding="utf-8")
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(path)))
    assert not component.isError(), [error.toString() for error in component.errors()]

    # Every value is worked out with only what a user's file has at the widget's top: import Yasb.Widgets, theme, and
    # the other settings only as settings.name
    settings = _settings(copy)
    group = "".join(
        f"        property var {name}: root.setting{index}\n"
        for index, (name, _) in enumerate(settings)
        if "." not in name
    )
    head = (
        "import QtQml\nimport Yasb.Widgets\n\nQtObject {\n    id: root\n\n    property QtObject theme\n"
        f"    readonly property QtObject settings: QtObject {{\n{group}    }}\n"
    )
    # The setting each line of the document holds, so a failure names the setting, not a line number
    names = [""] * (head.count("\n") + 1)
    values = ""
    for index, (name, value) in enumerate(settings):
        values += f"    property var setting{index}: {value}\n"
        names += [name] * (value.count("\n") + 1)
    document = f"{head}{values}}}\n"
    warnings: list[str] = []

    def warned(errors: list[QQmlError]) -> None:
        warnings.extend(f"settings.{names[error.line()]}: {error.description()}" for error in errors)

    engine.warnings.connect(warned)
    theme, _, _ = load_theme(engine, Revisions(), None, engine)
    values_component = QQmlComponent(engine)
    values_component.setData(QByteArray(document.encode()), QUrl.fromLocalFile(str(tmp_path / "Values.qml")))
    created = values_component.createWithInitialProperties({"theme": theme})
    assert created is not None, [error.toString() for error in values_component.errors()]
    assert not warnings, warnings


def test_copy_writes_the_settings_and_its_manifest(user_widgets: Path, capsys: pytest.CaptureFixture[str]):
    handler = CLIAddonsHandler()
    assert handler.install("clock") == 0
    path = user_widgets / "Clock" / "Clock.qml"
    assert '        format: "HH:mm"' in path.read_text(encoding="utf-8")
    manifest = json.loads((user_widgets / "Clock" / "manifest.json").read_text(encoding="utf-8"))
    assert list(manifest) == ["id", "title", "description", "version", "released"]
    assert manifest == widget_files.builtin_manifests()["Clock"]
    path.write_text("mine", encoding="utf-8")
    assert handler.install("Clock") == 1
    assert path.read_text(encoding="utf-8") == "mine"
    assert "Use --force to replace it" in capsys.readouterr().out


def test_force_replaces_a_copy_with_a_clean_one(user_widgets: Path):
    handler = CLIAddonsHandler()
    handler.install("Clock")
    (user_widgets / "Clock" / "extra.txt").write_text("x", encoding="utf-8")
    assert handler.install("clock", full=True, force=True) == 0
    builtin = {path.name for path in (widget_files.BUILTIN_WIDGETS_DIR / "Clock").iterdir()}
    assert {path.name for path in (user_widgets / "Clock").iterdir()} == builtin | {"manifest.json"}
    original = (widget_files.BUILTIN_WIDGETS_DIR / "Clock" / "Clock.qml").read_bytes()
    assert (user_widgets / "Clock" / "Clock.qml").read_bytes() == original
    assert handler.install("clock", force=True) == 0
    assert sorted(path.name for path in (user_widgets / "Clock").iterdir()) == ["Clock.qml", "manifest.json"]


def test_unknown_widgets_and_widgets_without_settings_are_refused(
    user_widgets: Path,
    tmp_path_factory: pytest.TempPathFactory,
    monkeypatch: pytest.MonkeyPatch,
    capsys: pytest.CaptureFixture[str],
):
    builtin = tmp_path_factory.mktemp("builtin")
    (builtin / "Plain").mkdir()
    (builtin / "Plain" / "Plain.qml").write_text("import QtQuick\n\nItem {}\n", encoding="utf-8")
    (builtin / "widgets.json").write_text(json.dumps({"widgets": [{"id": "Plain", "version": 1}]}), encoding="utf-8")
    monkeypatch.setattr(widget_files, "BUILTIN_WIDGETS_DIR", builtin)
    handler = CLIAddonsHandler()
    assert handler.install("nothing") == 1
    assert handler.install("plain") == 1
    assert "Use --full to install the whole widget" in capsys.readouterr().out
    assert not any(user_widgets.iterdir())


def test_list_shows_addons_and_copies_one_line_each_but_not_the_users_own_widgets(
    user_widgets: Path, capsys: pytest.CaptureFixture[str]
):
    handler = CLIAddonsHandler()
    (user_widgets / "Mine").mkdir()
    (user_widgets / "Mine" / "Mine.qml").write_text("import QtQuick\n\nItem {}\n", encoding="utf-8")
    assert handler.list() == 0
    assert capsys.readouterr().out.startswith("No addons or copies of YASB's widgets in ")

    handler.install("Clock")
    note = {"id": "amnweb.note", "title": "Note", "version": 2}
    (user_widgets / "amnweb.note").mkdir()
    (user_widgets / "amnweb.note" / "Note.qml").write_text("import QtQuick\n\nItem {}\n", encoding="utf-8")
    (user_widgets / "amnweb.note" / "manifest.json").write_text(json.dumps(note), encoding="utf-8")
    operations.write_files_list(user_widgets / "amnweb.note")
    own = user_widgets / "amnweb.own"
    own.mkdir()
    (own / "Own.qml").write_text("", encoding="utf-8")
    (own / "manifest.json").write_text(json.dumps({"id": "amnweb.own", "version": 1}), encoding="utf-8")
    capsys.readouterr()
    assert handler.list() == 0
    lines = capsys.readouterr().out.splitlines()
    assert [line.split() for line in lines] == [
        ["Name", "Id", "Type", "Version", "Source"],
        ["-" * len(lines[0])],
        ["Note", "amnweb.note", "widget", "2", operations.ADDONS_REPOSITORY],
        ["Clock", "Clock", "widget", "1", "YASB"],
    ]

    manifest = user_widgets / "Clock" / "manifest.json"
    manifest.write_text(manifest.read_text(encoding="utf-8").replace('"version": 1', '"version": 0'))
    handler.list()
    lines = capsys.readouterr().out.splitlines()
    assert lines[0].endswith("Warning")
    assert lines[3].endswith("copy of v0, YASB's Clock is v1")


def test_a_theme_or_layout_is_listed_only_when_yasb_installed_it(user_widgets: Path):
    for kind in ("themes", "layouts"):
        folder = user_widgets / kind / "someone.own"
        folder.mkdir(parents=True)
        (folder / "Own.qml").write_text("import QtQuick\n\nItem {}\n", encoding="utf-8")
    assert operations.installed() == []

    (user_widgets / "themes" / "someone.own" / "manifest.json").write_text('{"id": "someone.own"}', encoding="utf-8")
    assert operations.installed() == []
    operations.write_files_list(user_widgets / "themes" / "someone.own")
    assert [(addon_id, kind) for addon_id, kind, _ in operations.installed()] == [("someone.own", "theme")]


def test_update_refreshes_a_settings_copy_and_keeps_the_users_settings(
    user_widgets: Path, capsys: pytest.CaptureFixture[str]
):
    handler = CLIAddonsHandler()
    handler.install("Clock")
    path = user_widgets / "Clock" / "Clock.qml"
    text = path.read_text(encoding="utf-8").replace('        format: "HH:mm"', '        format: "HH"')
    text = text.replace("    settings {\n", "    settings {\n        gone: 1\n")
    path.write_text(text.replace("    }\n}\n", "    }\n    visible: false\n}\n"), encoding="utf-8")
    manifest = user_widgets / "Clock" / "manifest.json"
    manifest.write_text(manifest.read_text(encoding="utf-8").replace('"version": 1', '"version": 0'))
    capsys.readouterr()
    assert handler.update("clock") == 0
    out = capsys.readouterr().out
    assert "updated to v1. Removed settings: gone" in out
    lines = path.read_text(encoding="utf-8").splitlines()
    assert '        format: "HH"' in lines and '        locale: ""' in lines
    # Lines outside the settings block are kept as they are
    assert lines[-3:] == ["    }", "    visible: false", "}"]
    assert not any("gone" in line for line in lines)
    assert json.loads(manifest.read_text(encoding="utf-8"))["version"] == 1


def test_install_takes_the_newest_version_and_update_lists_before_it_changes_anything(
    user_widgets: Path, repository: dict[str, bytes], capsys: pytest.CaptureFixture[str]
):
    _publish(repository, "someone.note", "widget", 1, 2)
    handler = CLIAddonsHandler()
    assert handler.install("someone.note") == 0
    note = user_widgets / "someone.note" / "Note.qml"
    assert note.read_text(encoding="utf-8") == "// v2\n"
    assert handler.install("someone.note") == 1
    assert handler.install("someone.note", version=3, force=True) == 1
    assert handler.install("someone.note", version=1, force=True) == 0
    assert note.read_text(encoding="utf-8") == "// v1\n"
    _publish(repository, "someone.note", "widget", 1, 2, 4)
    capsys.readouterr()
    assert handler.update() == 0
    assert ["someone.note", "someone.note", "widget", "1", "4", operations.ADDONS_REPOSITORY] in [
        line.split() for line in capsys.readouterr().out.splitlines()
    ]
    assert note.read_text(encoding="utf-8") == "// v1\n"
    assert handler.update(everything=True) == 0
    assert note.read_text(encoding="utf-8") == "// v4\n"


def test_update_asks_first_when_the_user_changed_the_addon(
    user_widgets: Path,
    repository: dict[str, bytes],
    monkeypatch: pytest.MonkeyPatch,
    capsys: pytest.CaptureFixture[str],
):
    _publish(repository, "someone.note", "widget", 1)
    handler = CLIAddonsHandler()
    assert handler.install("someone.note") == 0
    note = user_widgets / "someone.note" / "Note.qml"
    monkeypatch.setattr("builtins.input", "n{:.0}".format)
    _publish(repository, "someone.note", "widget", 1, 2)
    assert handler.update(everything=True) == 0
    assert note.read_text(encoding="utf-8") == "// v2\n"

    note.write_text("// mine\n", encoding="utf-8")
    _publish(repository, "someone.note", "widget", 1, 2, 3)
    capsys.readouterr()
    assert handler.update(everything=True) == 0
    assert "You changed files in someone.note. Updating replaces your changes." in capsys.readouterr().out
    assert note.read_text(encoding="utf-8") == "// mine\n"
    monkeypatch.setattr("builtins.input", "y{:.0}".format)
    assert handler.update("someone.note") == 0
    assert note.read_text(encoding="utf-8") == "// v3\n"
    assert not operations.changed(note.parent)


def test_an_install_counts_as_one_and_replacing_it_as_an_update(
    user_widgets: Path, repository: dict[str, bytes], counted: list[tuple[str, dict[str, Any]]]
):
    _publish(repository, "someone.note", "widget", 1, 2)
    handler = CLIAddonsHandler()
    assert handler.install("someone.note", version=1) == 0
    assert _counted(counted) == [{"id": "someone.note", "version": 1, "kind": "install"}]
    assert handler.update("someone.note") == 0
    assert _counted(counted) == [{"id": "someone.note", "version": 2, "kind": "update"}]
    assert handler.install("someone.note", version=1, force=True) == 0
    assert _counted(counted) == [{"id": "someone.note", "version": 1, "kind": "update"}]
    repository[f"{ADDONS_RAW}/widgets/someone/note/2/note.zip"] = b"changed"
    assert handler.update("someone.note") == 1
    assert _counted(counted) == []


def test_nothing_is_counted_once_install_counts_are_off(
    user_widgets: Path,
    repository: dict[str, bytes],
    counted: list[tuple[str, dict[str, Any]]],
    tmp_path: Path,
    monkeypatch: pytest.MonkeyPatch,
):
    monkeypatch.setenv("LOCALAPPDATA", str(tmp_path / "data"))
    assert addon_settings.save(addon_settings.Settings(count_installs=False))
    _publish(repository, "someone.note", "widget", 1)
    assert CLIAddonsHandler().install("someone.note") == 0
    assert _counted(counted) == []


def test_the_statistics_notice_is_printed_once_before_the_first_install(
    user_widgets: Path, repository: dict[str, bytes], capsys: pytest.CaptureFixture[str]
):
    assert addon_settings.save(addon_settings.Settings())
    _publish(repository, "someone.note", "widget", 1, 2)
    assert CLIAddonsHandler().install("someone.note", version=1) == 0
    assert capsys.readouterr().out.startswith("Install statistics: YASB sends anonymous statistics")
    assert addon_settings.load().notice_seen
    assert CLIAddonsHandler().update("someone.note") == 0
    assert "Install statistics" not in capsys.readouterr().out


def test_a_config_counts_as_an_update_once_it_is_the_config(
    tmp_path: Path,
    repository: dict[str, bytes],
    counted: list[tuple[str, dict[str, Any]]],
    monkeypatch: pytest.MonkeyPatch,
):
    monkeypatch.setattr(operations, "DEFAULT_CONFIG_DIRECTORY", str(tmp_path / "yasb"))
    monkeypatch.setattr(operations, "is_process_running", set[str]().__contains__)
    monkeypatch.setattr("builtins.input", "y{:.0}".format)
    _publish(repository, "someone.frame", "config", 1, 2)
    handler = CLIAddonsHandler()
    assert handler.install("someone.frame", version=1) == 0
    assert _counted(counted) == [{"id": "someone.frame", "version": 1, "kind": "install"}]
    assert handler.update("someone.frame") == 0
    assert _counted(counted) == [{"id": "someone.frame", "version": 2, "kind": "update"}]


def test_a_copy_of_an_addon_isnt_listed_or_updated(
    user_widgets: Path, repository: dict[str, bytes], capsys: pytest.CaptureFixture[str]
):
    _publish(repository, "someone.note", "widget", 1)
    handler = CLIAddonsHandler()
    assert handler.install("someone.note") == 0
    copy = user_widgets / "someone.note2"
    copy.mkdir()
    for file in (user_widgets / "someone.note").iterdir():
        (copy / file.name).write_bytes(file.read_bytes())
    (copy / "Note.qml").rename(copy / "Note2.qml")
    _publish(repository, "someone.note", "widget", 1, 2)
    capsys.readouterr()
    assert handler.update("someone.note2") == 1
    assert capsys.readouterr().out.startswith("No widget, theme, layout or config named 'someone.note2'")
    assert handler.update(everything=True) == 0
    assert (copy / "Note2.qml").read_text(encoding="utf-8") == "// v1\n"
    assert (user_widgets / "someone.note" / "Note.qml").read_text(encoding="utf-8") == "// v2\n"


def _disable(repository: dict[str, bytes], reason: str, version: int | None = None, everything: bool = False) -> None:
    """Disables the addon published, one of its versions, or every addon, as yasb-addons' /addons command does."""
    url = f"{ADDONS_RAW}/index.json"
    index = json.loads(repository[url])
    if everything:
        index["disabled"] = reason
    elif version is None:
        index["addons"][0]["disabled"] = reason
    else:
        next(found for found in index["addons"][0]["versions"] if found["version"] == version)["disabled"] = reason
    repository[url] = json.dumps(index).encode()
    operations.forget_index()


def test_a_disabled_version_isnt_installed_and_is_kept_until_a_newer_one(
    user_widgets: Path, repository: dict[str, bytes], capsys: pytest.CaptureFixture[str]
):
    _publish(repository, "someone.note", "widget", 1, 2)
    handler = CLIAddonsHandler()
    assert handler.install("someone.note") == 0
    _disable(repository, "Loses notes", version=2)
    capsys.readouterr()
    assert handler.install("someone.note", version=2, force=True) == 1
    assert capsys.readouterr().out == f"Could not install someone.note: v2 is {operations.DISABLED}: Loses notes\n"
    assert handler.search("someone") == 0
    assert capsys.readouterr().out.splitlines()[2].split()[3] == "1"
    # An update never goes back to v1, it says why v2 is disabled
    assert handler.update(everything=True) == 0
    assert capsys.readouterr().out == f"someone.note: v2 is {operations.DISABLED}: Loses notes\n"
    assert (user_widgets / "someone.note" / "Note.qml").read_text(encoding="utf-8") == "// v2\n"
    _publish(repository, "someone.note", "widget", 1, 2, 3)
    _disable(repository, "Loses notes", version=2)
    assert handler.update("someone.note") == 0
    assert capsys.readouterr().out == "someone.note: updated to v3\n"


def test_a_disabled_addon_cant_be_found_or_installed_and_update_says_why(
    user_widgets: Path, repository: dict[str, bytes], capsys: pytest.CaptureFixture[str]
):
    _publish(repository, "someone.note", "widget", 1)
    handler = CLIAddonsHandler()
    assert handler.install("someone.note") == 0
    _publish(repository, "someone.note", "widget", 1, 2)
    _disable(repository, "Breaks the bar")
    capsys.readouterr()
    assert handler.install("someone.note", force=True) == 1
    assert capsys.readouterr().out == f"Could not install someone.note: {operations.DISABLED}: Breaks the bar\n"
    assert handler.search("someone") == 0
    assert capsys.readouterr().out == "No widgets or addons match 'someone'.\n"
    assert handler.update(everything=True) == 0
    assert capsys.readouterr().out == f"someone.note: {operations.DISABLED}: Breaks the bar\n"
    assert (user_widgets / "someone.note" / "Note.qml").read_text(encoding="utf-8") == "// v1\n"


def test_a_version_with_known_problems_is_installed_with_a_warning(
    user_widgets: Path, repository: dict[str, bytes], capsys: pytest.CaptureFixture[str]
):
    _publish(repository, "someone.note", "widget", 1, 2)
    repository[f"{ADDONS_RAW}/widgets/someone/note/2/changes.txt"] = b"Faster.\n"
    index = json.loads(repository[f"{ADDONS_RAW}/index.json"])
    index["addons"][0]["versions"][1]["issue"] = 88
    repository[f"{ADDONS_RAW}/index.json"] = json.dumps(index).encode()
    issue = f"{YASB_ADDONS}/issues/88"
    warning = f"note v2 has known problems. Some parts may not work with the newest YASB: {issue}\n"
    handler = CLIAddonsHandler()
    assert handler.show("someone.note") == 0
    assert f"Known Problems: {issue}\n" in capsys.readouterr().out
    assert handler.install("someone.note") == 0
    assert warning in capsys.readouterr().out
    assert operations.known_problems({"id": "someone.note", "version": 2})
    assert not operations.known_problems({"id": "someone.note", "version": 2, "source": "https://github.com/a/b"})
    assert handler.install("someone.note", version=1, force=True) == 0
    assert "known problems" not in capsys.readouterr().out
    assert not operations.known_problems({"id": "someone.note", "version": 1})


def test_with_every_addon_disabled_nothing_is_found_installed_or_updated(
    user_widgets: Path, repository: dict[str, bytes], capsys: pytest.CaptureFixture[str]
):
    _publish(repository, "someone.note", "widget", 1)
    handler = CLIAddonsHandler()
    assert handler.install("someone.note") == 0
    _publish(repository, "someone.note", "widget", 1, 2)
    _disable(repository, "Back soon", everything=True)
    capsys.readouterr()
    reason = f"every addon is {operations.DISABLED} for now: Back soon"
    assert handler.install("someone.clock") == 1
    assert capsys.readouterr().out == f"Could not install someone.clock: {reason}\n"
    assert handler.search("someone") == 1
    assert capsys.readouterr().out == f"Could not search {operations.ADDONS_REPOSITORY}: {reason}\n"
    assert handler.update(everything=True) == 1
    assert capsys.readouterr().out == f"someone.note: could not check for an update: {reason}\n"
    assert (user_widgets / "someone.note" / "Note.qml").read_text(encoding="utf-8") == "// v1\n"


def test_the_addons_come_from_yasbs_copy_when_github_cant_be_reached(
    user_widgets: Path, repository: dict[str, bytes], monkeypatch: pytest.MonkeyPatch
):
    _publish(repository, "someone.note", "widget", 1)
    copy = {url.replace(ADDONS_RAW, YASB_ADDONS_MIRROR): data for url, data in repository.items()}

    def download(url: str) -> bytes:
        if url.startswith(ADDONS_RAW):
            raise URLError("blocked")
        return copy[url]

    monkeypatch.setattr(operations, "download", download)
    assert CLIAddonsHandler().install("someone.note") == 0
    assert (user_widgets / "someone.note" / "Note.qml").read_text(encoding="utf-8") == "// v1\n"


@pytest.mark.parametrize(
    ("error", "message"),
    [
        (HTTPError(ADDONS_RAW, 404, "Not Found", Message(), None), "the server answered 404 Not Found"),
        (URLError("offline"), "could not reach the server"),
        (TimeoutError(), "the server did not answer in time"),
        (IncompleteRead(b""), "the connection to the server broke"),
    ],
)
def test_a_failed_download_says_what_went_wrong(error: Exception, message: str, monkeypatch: pytest.MonkeyPatch):
    monkeypatch.setattr(operations, "download", DOWNLOAD)
    monkeypatch.setattr(operations, "urlopen", Mock(side_effect=error))
    with pytest.raises(operations.DownloadError, match=message):
        operations.download(ADDONS_RAW)


def test_an_index_that_cant_be_read_is_tried_once_not_for_each_addon(
    user_widgets: Path, capsys: pytest.CaptureFixture[str], monkeypatch: pytest.MonkeyPatch
):
    for name in ("someone.note", "someone.lamp"):
        folder = user_widgets / name
        folder.mkdir()
        (folder / widget_files.file_name(name)).write_text("Item {}\n", encoding="utf-8")
        (folder / "manifest.json").write_text(json.dumps({"id": name, "version": 1}), encoding="utf-8")
        operations.write_files_list(folder)
    offline = Mock(side_effect=operations.DownloadError("could not reach the server"))
    monkeypatch.setattr(operations, "download", offline)
    assert CLIAddonsHandler().update() == 1
    assert capsys.readouterr().out.splitlines() == [
        "someone.lamp: could not check for an update: could not reach the server",
        "someone.note: could not check for an update: could not reach the server",
    ]
    assert offline.call_count == 2


def test_a_repository_without_a_manifest_says_so():
    with pytest.raises(ValueError, match="it has no manifest.json, or is private"):
        operations.repository_manifest("https://github.com/someone/note")


def test_search_lists_yasbs_widgets_and_the_addons(repository: dict[str, bytes], capsys: pytest.CaptureFixture[str]):
    handler = CLIAddonsHandler()
    _publish(repository, "someone.note", "widget", 1, 2)
    assert handler.search("nothing") == 0
    assert capsys.readouterr().out == "No widgets or addons match 'nothing'.\n"
    assert handler.search("SOMEONE") == 0
    assert capsys.readouterr().out.splitlines()[2].split() == [
        "note",
        "someone.note",
        "widget",
        "2",
        operations.ADDONS_REPOSITORY,
    ]
    assert handler.search("time and date") == 0
    assert capsys.readouterr().out.splitlines()[2].split() == ["Clock", "Clock", "widget", "1", "YASB"]


def test_show_prints_an_addon_its_newest_release_notes_and_the_versions_you_can_install(
    user_widgets: Path, repository: dict[str, bytes], capsys: pytest.CaptureFixture[str]
):
    _publish(repository, "someone.note", "widget", 1, 2)
    repository[f"{ADDONS_RAW}/widgets/someone/note/2/changes.txt"] = b"Keeps notes.\n\nFaster.\n"
    index = json.loads(repository[f"{ADDONS_RAW}/index.json"])
    index["addons"][0]["homepage"] = "https://example.com/note"
    index["addons"][0]["versions"][1]["releaseNotesUrl"] = "https://example.com/note/v2"
    repository[f"{ADDONS_RAW}/index.json"] = json.dumps(index).encode()
    handler = CLIAddonsHandler()
    assert handler.show("Someone.Note") == 0
    assert capsys.readouterr().out == (
        "Found note [someone.note]\n"
        "Version: 2\n"
        "Author: someone\n"
        "Type: widget\n"
        "Description: A widget\n"
        "Homepage: https://example.com/note\n"
        f"Source Url: {YASB_ADDONS}/tree/main/widgets/someone/note\n"
        "Released: 2026-01-02\n"
        "Release Notes:\n"
        "  Keeps notes.\n"
        "\n"
        "  Faster.\n"
        "Release Notes Url: https://example.com/note/v2\n"
    )
    assert handler.show("someone.note", versions=True) == 0
    assert capsys.readouterr().out == "Found note [someone.note]\nVersion\n-------\n2\n1\n"
    assert handler.install("someone.note", version=1) == 0
    capsys.readouterr()
    assert handler.show("someone.note") == 0
    assert capsys.readouterr().out.endswith(
        "Installed: 1\nRelease Notes:\n  Keeps notes.\n\n  Faster.\nRelease Notes Url: https://example.com/note/v2\n"
    )
    _disable(repository, "Loses notes", version=2)
    assert handler.show("someone.note", versions=True) == 0
    assert capsys.readouterr().out == "Found note [someone.note]\nVersion\n-------\n1\n"
    _disable(repository, "Gone")
    assert handler.show("someone.note") == 0
    out = capsys.readouterr().out
    assert out.endswith("Installed: 1\nDisabled: Gone\n")
    assert "Version" not in out


def test_show_prints_yasbs_widget_and_says_when_nothing_has_that_name(
    user_widgets: Path,
    repository: dict[str, bytes],
    capsys: pytest.CaptureFixture[str],
    monkeypatch: pytest.MonkeyPatch,
):
    clock = widget_files.builtin_manifests()["Clock"]
    handler = CLIAddonsHandler()
    assert handler.show("clock") == 0
    assert capsys.readouterr().out == (
        f"Found Clock [Clock]\nVersion: {clock['version']}\nAuthor: YASB\nType: widget\n"
        f"Description: {clock['description']}\nReleased: {clock['released']}\n"
    )
    assert handler.show("clock", versions=True) == 0
    assert capsys.readouterr().out == f"Found Clock [Clock]\nVersion\n-------\n{clock['version']}\n"
    assert handler.install("clock") == 0
    capsys.readouterr()
    assert handler.show("Clock") == 0
    assert capsys.readouterr().out.endswith(f"Installed: {clock['version']}\n")
    assert handler.show("nope") == 1
    assert (
        capsys.readouterr().out == "YASB has no widget 'nope'. Run 'yasbc addons search nope' to look for an addon.\n"
    )
    _publish(repository, "someone.note", "widget", 1)
    assert handler.show("someone.nope") == 1
    assert capsys.readouterr().out == (
        f"{operations.ADDONS_REPOSITORY} has no addon 'someone.nope'. Run 'yasbc addons search <text>' to look for one.\n"
    )
    monkeypatch.setattr(sys.stdout, "isatty", lambda: True)
    assert handler.show("clock") == 0
    assert capsys.readouterr().out.startswith("Found \033[96mClock [Clock]\033[0m\n\033[1mVersion:\033[0m ")


def test_a_theme_gets_its_own_folder_and_a_download_that_does_not_match_changes_nothing(
    user_widgets: Path, repository: dict[str, bytes]
):
    _publish(repository, "someone.nord", "theme", 1)
    handler = CLIAddonsHandler()
    assert handler.install("someone.nord") == 0
    themes = user_widgets / "themes"
    assert config_qml_file("someone.nord", themes) == (themes / "someone.nord" / "Nord.qml").resolve()
    url = next(url for url in repository if url.endswith(".zip"))
    repository[url] += b"\0"
    assert handler.install("someone.nord", force=True) == 1
    assert (themes / "someone.nord" / "Nord.qml").is_file()


def test_a_config_replaces_the_users_which_is_saved_first(
    tmp_path: Path, repository: dict[str, bytes], monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]
):
    config = tmp_path / "yasb"
    (config / "widgets" / "Mine").mkdir(parents=True)
    for name in ("config.yaml", ".env", "yasb.log", "widgets/Mine/Mine.qml"):
        (config / name).write_text(name)
    monkeypatch.setattr(operations, "DEFAULT_CONFIG_DIRECTORY", str(config))
    monkeypatch.setattr(operations, "is_process_running", set[str]().__contains__)
    monkeypatch.setattr("builtins.input", "y{:.0}".format)
    _publish(repository, "someone.frame", "config", 1)
    handler = CLIAddonsHandler()

    before = sorted(config.rglob("*"))
    with os.scandir(config / "widgets" / "Mine") as opened:
        next(opened)
        assert handler.install("someone.frame") == 1
    assert "widgets is in use, so nothing was changed" in capsys.readouterr().out
    assert sorted(config.rglob("*")) == before
    assert list(tmp_path.iterdir()) == [config]

    # A ZIP file can't hold a date before 1980
    os.utime(config / "config.yaml", (0, 0))
    assert handler.install("someone.frame") == 1
    assert sorted(config.rglob("*")) == before
    os.utime(config / "config.yaml")

    assert handler.install("someone.frame") == 0
    assert sorted(path.name for path in config.iterdir()) == [".env", "Frame.qml", "manifest.json", "yasb.log"]
    capsys.readouterr()
    handler.list()
    row = capsys.readouterr().out.splitlines()[2].split()
    assert row == ["yasb", "someone.frame", "config", "1", operations.ADDONS_REPOSITORY]
    assert sorted(path.name for path in tmp_path.iterdir()) == ["yasb", "yasb-backups"]
    backup = next((tmp_path / "yasb-backups").glob("backup_mine_*.zip"))
    with zipfile.ZipFile(backup) as archive:
        assert {"config.yaml", "widgets/Mine/Mine.qml"} <= set(archive.namelist())
        assert not {".env", "yasb.log"} & set(archive.namelist())

    _publish(repository, "someone.frame", "config", 1, 2)
    capsys.readouterr()
    assert handler.update() == 0
    assert ["yasb", "someone.frame", "config", "1", "2", operations.ADDONS_REPOSITORY] in [
        line.split() for line in capsys.readouterr().out.splitlines()
    ]
    # Only by its id, as it replaces the whole config
    assert handler.update(everything=True) == 0
    assert (config / "Frame.qml").read_text() == "// v1\n"
    assert handler.update("someone.frame") == 0
    assert (config / "Frame.qml").read_text() == "// v2\n"
    # Once installed, it is saved under its own id
    assert list((tmp_path / "yasb-backups").glob("backup_someone.frame_*.zip"))


def test_an_addon_installs_from_github_and_updates_from_there(
    user_widgets: Path,
    repository: dict[str, bytes],
    monkeypatch: pytest.MonkeyPatch,
    capsys: pytest.CaptureFixture[str],
):
    link = "https://github.com/Someone/my-note"
    # Only a link's id is checked against the repository's, which has to be there to be read
    _publish(repository, "amnweb.clock", "widget", 1)
    manifest: dict[str, object] = {
        "id": "someone.note",
        "type": "widget",
        "title": "Note",
        "description": "A note",
        "version": 1,
    }

    def push(**changes: object) -> None:
        manifest.update(changes)
        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, "w") as archive:
            for name in ("Note.qml", ".github/workflow.yaml", "icons/note.svg"):
                archive.writestr(f"my-note-abc/{name}", f"v{manifest['version']}")
            archive.writestr("my-note-abc/manifest.json", json.dumps(manifest))
        repository["https://raw.githubusercontent.com/Someone/my-note/HEAD/manifest.json"] = json.dumps(
            manifest
        ).encode()
        repository[f"{link}/archive/HEAD.zip"] = buffer.getvalue()

    handler = CLIAddonsHandler()
    note = user_widgets / "someone.note"
    monkeypatch.setattr("builtins.input", "y{:.0}".format)
    for changes in ({"id": "amnweb.note"}, {"type": "script"}, {"title": "a\033[2Jb"}, {"version": "1"}):
        kept = dict(manifest)
        push(**changes)
        assert handler.install(link) == 1
        manifest = kept
    push()
    assert handler.install("https://example.com/Someone/my-note") == 1
    with monkeypatch.context() as answer:
        answer.setattr("builtins.input", "n{:.0}".format)
        assert handler.install(link) == 1
    assert not note.exists()

    capsys.readouterr()
    assert handler.install(f"{link}.git") == 0
    assert "not responsible for any damage" in capsys.readouterr().out
    assert sorted(path.name for path in note.iterdir()) == [operations.FILES_LIST, "Note.qml", "icons", "manifest.json"]
    assert json.loads((note / "manifest.json").read_text(encoding="utf-8")) == {**manifest, "source": link}
    handler.list()
    assert ["Note", "someone.note", "widget", "1", "Someone/my-note"] in [
        line.split() for line in capsys.readouterr().out.splitlines()
    ]

    push(version=2)
    assert handler.update("someone.note") == 0
    assert (note / "Note.qml").read_text() == "v2"
    installed = note / "manifest.json"
    text = installed.read_text(encoding="utf-8")
    installed.write_text(text.replace("https://github.com", "https://example.com"), encoding="utf-8")
    assert handler.update("someone.note") == 1
    assert "only GitHub repositories work" in capsys.readouterr().out
    installed.write_text(text, encoding="utf-8")
    push(version=3, id="someone.other")
    handler.update("someone.note")
    assert "now holds the widget someone.other" in capsys.readouterr().out
    assert (note / "Note.qml").read_text() == "v2"


def test_a_link_cant_bring_an_id_the_addons_repository_has(
    user_widgets: Path, repository: dict[str, bytes], capsys: pytest.CaptureFixture[str]
):
    manifest = {"id": "someone.note", "type": "widget", "title": "Note", "description": "A note", "version": 1}
    repository["https://raw.githubusercontent.com/Someone/note/HEAD/manifest.json"] = json.dumps(manifest).encode()
    _publish(repository, "someone.note", "widget", 1)
    assert CLIAddonsHandler().install("https://github.com/Someone/note") == 1
    assert f"someone.note is already an addon in {operations.ADDONS_REPOSITORY}" in capsys.readouterr().out
    assert not (user_widgets / "someone.note").exists()


def test_install_copies_yasbs_own_widget(user_widgets: Path):
    handler = CLIAddonsHandler()
    assert handler.install("clock", version=1) == 1
    assert handler.install("someone.note", full=True) == 1
    assert handler.install("clock") == 0
    assert (user_widgets / "Clock" / "Clock.qml").is_file()
