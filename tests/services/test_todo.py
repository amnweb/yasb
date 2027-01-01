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
from core.services.todo.service import TodoList
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait

QML_FILE = Path(__file__).resolve().parents[2] / "src" / "core" / "qml" / "Yasb" / "Widgets" / "Todo" / "Todo.qml"


@cache
def _register_todo_qml() -> None:
    register_qml_types()


def test_add_toggle_update_delete_and_counts(qapp: QGuiApplication, tmp_path: Path) -> None:
    todo = TodoList(data_path=str(tmp_path / "tasks.json"))
    assert todo.count == 0
    assert todo.completedCount == 0
    assert todo.pendingCount == 0
    assert todo.add("   ") == -1

    t1 = todo.add("Buy milk", "2% gallon", "today")
    t2 = todo.add("Write tests")
    assert t1 > 0 and t2 > t1
    assert todo.count == 2
    assert todo.pendingCount == 2
    assert todo.completedCount == 0

    assert todo.toggle(t1)
    assert todo.pendingCount == 1
    assert todo.completedCount == 1
    assert not todo.toggle(9999)

    assert todo.update(t2, "Write unit tests", "pytest", "urgent")
    updated = next(item for item in todo.tasks if item["id"] == t2)
    assert updated["title"] == "Write unit tests"
    assert updated["description"] == "pytest"
    assert updated["category"] == "urgent"
    assert not todo.update(9999, "Nope")

    assert todo.delete(t1)
    assert todo.count == 1
    assert todo.pendingCount == 1
    assert todo.completedCount == 0
    assert not todo.delete(9999)
    sip.delete(todo)


def test_filter_and_clear_completed(qapp: QGuiApplication, tmp_path: Path) -> None:
    todo = TodoList(data_path=str(tmp_path / "tasks.json"))
    t1 = todo.add("Task 1", "", "urgent")
    t2 = todo.add("Task 2", "", "default")
    t3 = todo.add("Task 3", "", "urgent")
    todo.toggle(t1)

    todo.filter("pending")
    assert [t["id"] for t in todo.tasks] == [t2, t3]
    assert todo.count == 3

    todo.filter("completed")
    assert [t["id"] for t in todo.tasks] == [t1]

    todo.filter("urgent")
    assert [t["id"] for t in todo.tasks] == [t1, t3]

    todo.filter("all")
    assert len(todo.tasks) == 3

    removed = todo.clearCompleted()
    assert removed == 1
    assert todo.count == 2
    assert todo.completedCount == 0
    assert todo.clearCompleted() == 0
    sip.delete(todo)


def test_batched_atomic_persistence_and_default_app_data_path(
    qapp: QGuiApplication, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    target = tmp_path / "nested" / "todo.json"
    todo = TodoList(data_path=str(target))
    for i in range(25):
        todo.add(f"Task {i}")
    # Batched write has not flushed synchronously before the event loop runs
    assert not target.exists()
    wait(10)
    assert target.exists()
    data = json.loads(target.read_text(encoding="utf-8"))
    assert len(data) == 25
    assert not target.with_name(f"{target.name}.tmp").exists()

    reloaded = TodoList(data_path=str(target))
    assert reloaded.count == 25
    assert reloaded.tasks[0]["title"] == "Task 0"
    sip.delete(todo)
    sip.delete(reloaded)

    local_app = tmp_path / "localappdata"
    monkeypatch.setenv("LOCALAPPDATA", str(local_app))
    default_todo = TodoList()
    default_todo.add("Default path task")
    default_todo.flush()
    expected = local_app / "YASB" / "services" / "todo" / "tasks.json"
    assert expected.is_file()
    sip.delete(default_todo)


def test_todo_qml_loads_and_updates_label(
    qapp: QGuiApplication, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    monkeypatch.setenv("LOCALAPPDATA", str(tmp_path / "localappdata"))
    _register_todo_qml()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []
    engine.warnings.connect(lambda errs: warnings.extend(e.toString() for e in errs))

    component = QQmlComponent(engine, QUrl.fromLocalFile(str(QML_FILE)))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [e.toString() for e in component.errors()]

    label = find_item(widget, "label")
    assert label is not None
    service = widget.findChild(TodoList)
    assert service is not None

    service.add("Ship Todo widget")
    assert "1" in label.property("text")
    assert not warnings
    sip.delete(widget)


def test_load_sanitizes_nulls_bool_ids_duplicate_ids_and_noop_update(qapp: QGuiApplication, tmp_path: Path) -> None:
    target = tmp_path / "dirty.json"
    target.write_text(
        json.dumps(
            [
                {"id": 1, "title": None, "description": "skip me"},
                {
                    "id": True,
                    "title": "Bool id",
                    "description": None,
                    "category": None,
                    "createdAt": None,
                    "order": True,
                },
                {"id": 1, "title": "Dup id", "order": 5},
                {"id": 1, "title": "Dup id 2"},
            ]
        ),
        encoding="utf-8",
    )
    todo = TodoList(data_path=str(target))
    assert todo.count == 3
    ids = [task["id"] for task in todo.tasks]
    assert len(set(ids)) == 3
    assert all(type(tid) is int and tid > 0 for tid in ids)
    first = todo.tasks[0]
    assert first["description"] == ""
    assert first["category"] == "default"
    assert first["createdAt"] == ""
    assert type(first["order"]) is int and first["order"] == 1

    new_id = todo.add("Next")
    assert new_id not in ids
    assert todo.tasks[-1]["order"] == 6
    todo.flush()

    assert not todo._writer._dirty
    assert todo.update(first["id"], "Bool id", "", "default")
    assert not todo._writer._dirty
    sip.delete(todo)
