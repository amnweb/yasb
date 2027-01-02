# pyright: reportPrivateUsage=false

import json
from functools import cache
from pathlib import Path

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem

from core.qml_types import register_qml_types
from core.services.notes.service import NotesStore
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait

QML_FILE = Path(__file__).resolve().parents[2] / "src" / "core" / "qml" / "Yasb" / "Widgets" / "Notes" / "Notes.qml"


@cache
def _register_notes_qml() -> None:
    register_qml_types()


def test_add_update_delete_and_copy(qapp: QGuiApplication, tmp_path: Path) -> None:
    store = NotesStore(data_path=str(tmp_path / "notes.json"))
    assert store.count == 0
    assert store.add("   \n  ") == -1

    n1 = store.add("First note")
    n2 = store.add("Second note")
    assert n1 > 0 and n2 > n1
    assert store.count == 2
    assert store.notes[0]["id"] == n2

    assert store.update(n1, "Updated first note")
    assert next(n for n in store.notes if n["id"] == n1)["text"] == "Updated first note"
    assert not store.update(9999, "Missing")
    assert not store.update(n1, "   ")

    assert store.copy(n1)
    assert QGuiApplication.clipboard().text() == "Updated first note"
    assert not store.copy(9999)

    assert store.delete(n2)
    assert store.count == 1
    assert not store.delete(9999)
    sip.delete(store)


def test_batched_atomic_persistence_and_default_app_data_path(
    qapp: QGuiApplication, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    target = tmp_path / "nested" / "notes.json"
    store = NotesStore(data_path=str(target))
    for i in range(15):
        store.add(f"Note {i}")
    assert not target.exists()
    wait(10)
    assert target.exists()
    data = json.loads(target.read_text(encoding="utf-8"))
    assert len(data) == 15
    assert not target.with_name(f"{target.name}.tmp").exists()

    reloaded = NotesStore(data_path=str(target))
    assert reloaded.count == 15
    assert reloaded.notes[0]["text"] == "Note 14"
    sip.delete(store)
    sip.delete(reloaded)

    local_app = tmp_path / "localappdata"
    monkeypatch.setenv("LOCALAPPDATA", str(local_app))
    default_store = NotesStore()
    default_store.add("Default note")
    default_store.flush()
    expected = local_app / "YASB" / "services" / "notes" / "notes.json"
    assert expected.is_file()
    sip.delete(default_store)


def test_notes_qml_loads_and_updates_label(
    qapp: QGuiApplication, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    monkeypatch.setenv("LOCALAPPDATA", str(tmp_path / "localappdata"))
    _register_notes_qml()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []
    engine.warnings.connect(lambda errs: warnings.extend(e.toString() for e in errs))

    component = QQmlComponent(engine, QUrl.fromLocalFile(str(QML_FILE)))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [e.toString() for e in component.errors()]

    label = find_item(widget, "label")
    assert label is not None
    service = widget.findChild(NotesStore)
    assert service is not None

    service.add("Quick memo")
    assert "1" in label.property("text")
    assert not warnings
    sip.delete(widget)


def test_load_sanitizes_nulls_bool_ids_duplicate_ids_and_noop_update(qapp: QGuiApplication, tmp_path: Path) -> None:
    target = tmp_path / "dirty_notes.json"
    target.write_text(
        json.dumps(
            [
                {"id": 1, "text": None},
                {"id": True, "text": None, "note": "Fallback", "createdAt": None, "updatedAt": None},
                {"id": 1, "text": "Dup 1"},
                {"id": 1, "text": "Dup 2"},
            ]
        ),
        encoding="utf-8",
    )
    store = NotesStore(data_path=str(target))
    assert store.count == 3
    ids = [note["id"] for note in store.notes]
    assert len(set(ids)) == 3
    assert all(type(nid) is int and nid > 0 for nid in ids)
    assert store.notes[0]["text"] == "Fallback"
    assert store.notes[0]["createdAt"] == ""
    assert store.notes[0]["updatedAt"] == ""
    store.flush()

    assert not store._writer._dirty
    assert store.update(store.notes[0]["id"], "Fallback")
    assert not store._writer._dirty
    sip.delete(store)
