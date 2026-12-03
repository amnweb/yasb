import json
import os
from pathlib import Path

import pytest
from PyQt6.QtCore import QByteArray, QObject, QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine

from core.qml_types import register_qml_types
from core.utils.file_store import FileStore
from settings import DEFAULT_CONFIG_DIRECTORY, QML_IMPORT_PATH


def test_a_file_is_written_and_read_back_with_its_folder_created(tmp_path: Path):
    store = FileStore()
    file = tmp_path / "new folder" / "data.json"
    assert store.write(str(file), '{"text": "héllo ✓"}')
    assert store.exists(str(file))
    assert store.read(str(file)) == '{"text": "héllo ✓"}'
    assert file.read_bytes() == '{"text": "héllo ✓"}'.encode()
    assert not file.with_name("data.json.tmp").exists()


@pytest.mark.parametrize("name", ["data.txt", "items.data", "list.csv", "settings.ini", "no-extension"])
def test_a_file_of_any_name_keeps_the_text_as_given(tmp_path: Path, name: str):
    store = FileStore()
    text = "first line\nsecond, with a comma; and = signs\n"
    assert store.write(str(tmp_path / name), text)
    assert store.read(str(tmp_path / name)) == text
    assert (tmp_path / name).read_bytes() == text.encode()


def test_a_missing_file_reads_as_empty(tmp_path: Path):
    store = FileStore()
    assert store.read(str(tmp_path / "missing.json")) == ""
    assert not store.exists(str(tmp_path / "missing.json"))


def test_line_ends_and_a_byte_order_mark_are_kept_and_skipped(tmp_path: Path):
    store = FileStore()
    file = tmp_path / "lines.txt"
    store.write(str(file), "one\ntwo\r\nthree")
    assert file.read_bytes() == b"one\ntwo\r\nthree"
    assert store.read(str(file)) == "one\ntwo\r\nthree"
    file.write_bytes(b"\xef\xbb\xbf{}")
    assert store.read(str(file)) == "{}"


def test_paths_take_file_urls_variables_and_the_config_folder(tmp_path: Path, monkeypatch: pytest.MonkeyPatch):
    monkeypatch.setenv("YASB_TEST_DIR", str(tmp_path))
    store = FileStore()
    assert store.resolve("%YASB_TEST_DIR%\\a.json") == str(tmp_path / "a.json")
    assert store.resolve(QUrl.fromLocalFile(str(tmp_path / "b c.json")).toString()) == str(tmp_path / "b c.json")
    assert store.resolve("data\\c.json") == str(Path(DEFAULT_CONFIG_DIRECTORY) / "data" / "c.json")
    assert store.resolve("  ") == ""


def test_a_file_that_cant_be_written_returns_false(tmp_path: Path):
    store = FileStore()
    folder = tmp_path / "taken"
    folder.mkdir()
    assert not store.write(str(folder), "text")
    assert not store.write("", "text")
    assert not (tmp_path / "taken.tmp").exists()


def test_qml_writes_and_reads_json_by_the_singleton(qapp: QGuiApplication, tmp_path: Path):
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    file = QUrl.fromLocalFile(str(tmp_path / "data.json")).toString()
    component = QQmlComponent(engine)
    component.setData(
        QByteArray(
            (
                "import QtQml\nimport Yasb\nQtObject {\n"
                f'    readonly property bool written: FileStore.write("{file}", JSON.stringify({{ items: ["a", "b"] }}))\n'
                f'    readonly property int count: written ? JSON.parse(FileStore.read("{file}")).items.length : -1\n'
                "}"
            ).encode()
        ),
        QUrl(),
    )
    item = component.create()
    assert isinstance(item, QObject), [error.toString() for error in component.errors()]
    assert item.property("written") is True
    assert item.property("count") == 2
    assert json.loads((tmp_path / "data.json").read_text(encoding="utf-8")) == {"items": ["a", "b"]}
    assert os.path.isfile(tmp_path / "data.json")
