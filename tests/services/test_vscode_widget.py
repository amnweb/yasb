import json
import os
import sqlite3
from contextlib import closing
from pathlib import Path

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine, QQmlProperty
from PyQt6.QtQuick import QQuickItem, QQuickWindow

from core.qml_types import register_qml_types
from core.services.vscode import recents as recents_module
from core.services.vscode.recents import VSCodeRecents
from core.widget_files import BUILTIN_WIDGETS_DIR
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait


def _write_state_db(db_path: Path, entries: list[dict]) -> None:
    db_path.parent.mkdir(parents=True, exist_ok=True)
    with closing(sqlite3.connect(db_path)) as conn:
        conn.execute("CREATE TABLE IF NOT EXISTS ItemTable (key TEXT PRIMARY KEY, value BLOB)")
        conn.execute(
            "INSERT OR REPLACE INTO ItemTable (key, value) VALUES (?, ?)",
            ("history.recentlyOpenedPathsList", json.dumps({"entries": entries})),
        )
        conn.commit()


def test_recents_uses_get_state_db_path_and_wal_mtime_cache(
    qapp: QGuiApplication, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
):
    db_path = tmp_path / "state.vscdb"
    proj_dir = tmp_path / "alpha"
    proj_dir.mkdir()
    entries = [
        {"folderUri": proj_dir.as_uri(), "label": "Alpha"},
        {"fileUri": (tmp_path / "notes.md").as_uri()},
        {
            "folderUri": "vscode-remote://wsl+Ubuntu/home/dev/api",
            "remoteAuthority": "wsl+Ubuntu",
        },
    ]
    _write_state_db(db_path, entries)
    monkeypatch.setattr(recents_module, "get_state_db_path", lambda: str(db_path))

    connect_calls = 0
    real_connect = sqlite3.connect

    def counting_connect(*args, **kwargs):
        nonlocal connect_calls
        connect_calls += 1
        return real_connect(*args, **kwargs)

    monkeypatch.setattr(recents_module.sqlite3, "connect", counting_connect)

    model = VSCodeRecents()
    model.refresh()
    assert connect_calls == 1
    projects = model.property("projects")
    assert len(projects) == 3
    assert projects[0]["name"] == "Alpha"
    assert projects[0]["type"] == "folder"
    assert not projects[0]["isRemote"]
    assert projects[1]["name"] == "notes.md"
    assert projects[1]["type"] == "file"
    assert projects[2]["isRemote"]
    assert "WSL" in projects[2]["subtitle"]

    # Cache hit: neither db nor -wal changed
    model.refresh()
    assert connect_calls == 1

    # -wal change invalidates cache
    wal_path = Path(str(db_path) + "-wal")
    wal_path.write_bytes(b"wal-1")
    model.refresh()
    assert connect_calls == 2

    # Repeat hit with unchanged -wal
    model.refresh()
    assert connect_calls == 2

    # Touching -wal invalidates again
    stat = wal_path.stat()
    os.utime(wal_path, ns=(stat.st_atime_ns, stat.st_mtime_ns + 1_000_000))
    model.refresh()
    assert connect_calls == 3

    # Missing db clears projects cleanly
    db_path.unlink()
    wal_path.unlink()
    model.refresh()
    assert model.property("projects") == []


def test_recents_open_launches_vscode_with_uri_flag(
    qapp: QGuiApplication, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
):
    db_path = tmp_path / "state.vscdb"
    folder_uri = (tmp_path / "repo").as_uri()
    file_uri = (tmp_path / "readme.md").as_uri()
    _write_state_db(db_path, [{"folderUri": folder_uri}, {"fileUri": file_uri}])

    opened: list[tuple[str, str | None]] = []
    monkeypatch.setattr(
        recents_module,
        "shell_open",
        lambda file, parameters=None, **_kwargs: opened.append((file, parameters)),
    )

    model = VSCodeRecents()
    model.setProperty("stateStoragePath", str(db_path))
    model.setProperty("cliCommand", "code-insiders")
    model.refresh()
    model.open(folder_uri)
    model.open(file_uri)

    assert len(opened) == 2
    assert opened[0][0] == "code-insiders" and f"--folder-uri {folder_uri}" in (opened[0][1] or "")
    assert opened[1][0] == "code-insiders" and f"--file-uri {file_uri}" in (opened[1][1] or "")


def test_vscode_qml_popup_filters_and_opens(qapp: QGuiApplication, tmp_path: Path, monkeypatch: pytest.MonkeyPatch):
    db_path = tmp_path / "state.vscdb"
    _write_state_db(
        db_path,
        [
            {"folderUri": (tmp_path / "proj-one").as_uri(), "label": "ProjOne"},
            {"fileUri": (tmp_path / "todo.txt").as_uri()},
            {"folderUri": "vscode-remote://ssh-remote+box/srv/app", "remoteAuthority": "ssh-remote+box"},
        ],
    )
    opened: list[tuple[str, str | None]] = []
    monkeypatch.setattr(
        recents_module,
        "shell_open",
        lambda file, parameters=None, **_kwargs: opened.append((file, parameters)),
    )

    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []
    engine.warnings.connect(lambda errors: warnings.extend(e.toString() for e in errors))

    component = QQmlComponent(engine, QUrl.fromLocalFile(str(BUILTIN_WIDGETS_DIR / "Vscode" / "Vscode.qml")))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [error.toString() for error in component.errors()]
    try:
        settings = widget.property("settings")
        settings.setProperty("stateStoragePath", str(db_path))
        settings.setProperty("popupOpenDuration", 0)
        settings.setProperty("popupCloseDuration", 0)

        widget.metaObject().invokeMethod(widget, "openPopup")
        wait(30)
        popup = widget.findChild(object, "popup")
        assert popup is not None and popup.property("visible")
        window = QQmlProperty.read(popup, "window")
        assert isinstance(window, QQuickWindow)
        content = window.contentItem()
        assert content is not None

        assert len(popup.property("filteredProjects").toVariant()) == 3

        search = find_item(content, "searchInput")
        assert search is not None
        search.setProperty("text", "todo")
        wait(10)
        filtered = popup.property("filteredProjects").toVariant()
        assert len(filtered) == 1 and filtered[0]["name"] == "todo.txt"

        search.setProperty("text", "")
        filter_remote = find_item(content, "filterRemote")
        assert filter_remote is not None
        filter_remote.metaObject().invokeMethod(filter_remote, "trigger")
        wait(10)
        filtered = popup.property("filteredProjects").toVariant()
        assert len(filtered) == 1 and filtered[0]["isRemote"]

        row = find_item(content, "project-0")
        assert row is not None
        row.metaObject().invokeMethod(row, "trigger")
        wait(20)
        assert len(opened) == 1
        assert "ssh-remote+box" in (opened[0][1] or "")
        assert not popup.property("visible")
        assert not warnings
    finally:
        sip.delete(widget)


def test_recents_handles_special_chars_unc_and_whitespace_cli(
    qapp: QGuiApplication, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
):
    db_path = tmp_path / "user#1 %20 dir" / "state.vscdb"
    _write_state_db(
        db_path,
        [
            {"folderUri": "file://fileserver/share/repo"},
        ],
    )
    opened: list[tuple[str, str | None]] = []
    monkeypatch.setattr(
        recents_module,
        "shell_open",
        lambda file, parameters=None, **_kwargs: opened.append((file, parameters)),
    )

    model = VSCodeRecents()
    model.setProperty("stateStoragePath", str(db_path))
    model.setProperty("cliCommand", "   ")
    model.refresh()
    projects = model.property("projects")
    assert len(projects) == 1
    assert projects[0]["path"] == "//fileserver/share/repo"

    model.open("file://fileserver/share/repo")
    assert len(opened) == 1
    assert opened[0][0] == "code"


def test_vscode_qml_defers_filtering_while_popup_closed(
    qapp: QGuiApplication, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
):
    db_path = tmp_path / "state.vscdb"
    _write_state_db(db_path, [{"folderUri": (tmp_path / "proj-one").as_uri(), "label": "ProjOne"}])

    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []
    engine.warnings.connect(lambda errors: warnings.extend(e.toString() for e in errors))

    component = QQmlComponent(engine, QUrl.fromLocalFile(str(BUILTIN_WIDGETS_DIR / "Vscode" / "Vscode.qml")))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [error.toString() for error in component.errors()]
    try:
        settings = widget.property("settings")
        settings.setProperty("stateStoragePath", str(db_path))
        settings.setProperty("popupOpenDuration", 0)
        settings.setProperty("popupCloseDuration", 0)
        wait(20)
        popup = widget.findChild(object, "popup")
        assert popup is not None
        assert not popup.property("visible")
        assert popup.property("filteredProjects").toVariant() == []
        assert not warnings
    finally:
        sip.delete(widget)
