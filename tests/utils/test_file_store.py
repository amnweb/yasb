import _winapi
import json
import os
from pathlib import Path

import pytest
from PyQt6.QtCore import QByteArray, QObject, QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine

from core.qml_types import register_qml_types
from core.utils import file_store
from core.utils.file_store import FileStore
from core.utils.system import app_data_path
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


@pytest.fixture
def config(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> Path:
    monkeypatch.setattr(file_store, "CONFIG_FOLDER", tmp_path)
    monkeypatch.setattr(
        file_store, "ADDON_FOLDERS", tuple(tmp_path / name for name in ("widgets", "themes", "layouts"))
    )
    return tmp_path


@pytest.fixture(scope="module")
def engine(qapp: QGuiApplication) -> QQmlEngine:
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    return engine


def _addon_file(engine: QQmlEngine, file: Path) -> QObject:
    """Writes a QML file that declares a DataFolder, and creates it."""
    file.parent.mkdir(parents=True, exist_ok=True)
    file.write_text(
        "import QtQml\nimport Yasb.Common\nQtObject {\n    property DataFolder folder: DataFolder {}\n}\n",
        encoding="utf-8",
    )
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(file)))
    item = component.create()
    assert isinstance(item, QObject), [error.toString() for error in component.errors()]
    return item


def _data_path(item: QObject, name: str = "state.json") -> str:
    return FileStore().dataPath(item.property("folder"), name)


def test_each_addon_gets_a_data_folder_named_after_its_folder(engine: QQmlEngine, config: Path):
    data = app_data_path() / "data"
    one = _addon_file(engine, config / "widgets" / "amnweb.one" / "One.qml")
    part = _addon_file(engine, config / "widgets" / "amnweb.one" / "parts" / "Part.qml")
    two = _addon_file(engine, config / "widgets" / "amnweb.two" / "Two.qml")
    theme = _addon_file(engine, config / "themes" / "amnweb.dark" / "Dark.qml")
    assert _data_path(one) == str(data / "amnweb.one" / "state.json")
    assert _data_path(one, "cache/icons.json") == str(data / "amnweb.one" / "cache" / "icons.json")
    assert _data_path(part) == str(data / "amnweb.one" / "state.json")
    assert _data_path(two) == str(data / "amnweb.two" / "state.json")
    assert _data_path(theme) == str(data / "amnweb.dark" / "state.json")


@pytest.mark.parametrize("name", ["", "  ", r"..\other\state.json", "cache/../../state.json", r"C:\state.json"])
def test_a_name_that_leaves_the_data_folder_gives_no_path(engine: QQmlEngine, config: Path, name: str):
    one = _addon_file(engine, config / "widgets" / "amnweb.one" / "One.qml")
    assert _data_path(one, name) == ""


def test_a_data_folder_outside_an_addon_folder_gives_no_path(engine: QQmlEngine, config: Path):
    outside = _addon_file(engine, config / "other" / "amnweb.one" / "One.qml")
    loose_theme = _addon_file(engine, config / "themes" / "Theme.qml")
    assert _data_path(outside) == ""
    assert _data_path(loose_theme) == ""


def test_a_config_behind_a_junction_still_gives_data_folders(engine: QQmlEngine, config: Path):
    real = config / "repo" / "widgets"
    real.mkdir(parents=True)
    _winapi.CreateJunction(str(real), str(config / "widgets"))
    # YASB loads files by their real path, behind the junction
    tasks = _addon_file(engine, real / "avodahrwx.tasks" / "TasksState.qml")
    assert _data_path(tasks) == str(app_data_path() / "data" / "avodahrwx.tasks" / "state.json")


def test_your_own_widget_gets_a_data_folder_named_after_its_folder(engine: QQmlEngine, config: Path):
    clicks = _addon_file(engine, config / "widgets" / "Clicks" / "Clicks.qml")
    assert _data_path(clicks) == str(app_data_path() / "data" / "Clicks" / "state.json")


def test_an_installed_config_keeps_its_data_under_its_id_and_an_addon_in_it_its_own(engine: QQmlEngine, config: Path):
    (config / "manifest.json").write_text('{"id": "someone.frame"}', encoding="utf-8")
    data = app_data_path() / "data"
    notes = _addon_file(engine, config / "widgets" / "FrameNotes" / "FrameNotes.qml")
    mine = _addon_file(engine, config / "widgets" / "MyClock" / "MyClock.qml")
    layout = _addon_file(engine, config / "layouts" / "frame.qml")
    addon = _addon_file(engine, config / "widgets" / "amnweb.todo" / "Todo.qml")
    assert _data_path(notes) == str(data / "someone.frame" / "FrameNotes" / "state.json")
    assert _data_path(mine) == str(data / "someone.frame" / "MyClock" / "state.json")
    assert _data_path(layout) == str(data / "someone.frame" / "state.json")
    assert _data_path(addon) == str(data / "amnweb.todo" / "state.json")


@pytest.mark.parametrize("manifest", ["{oops", "[]", '{"title": "Frame"}', '{"id": "Frame"}', r'{"id": "..\\other"}'])
def test_a_config_manifest_without_an_addon_id_counts_as_your_own_config(
    engine: QQmlEngine, config: Path, manifest: str
):
    (config / "manifest.json").write_text(manifest, encoding="utf-8")
    notes = _addon_file(engine, config / "widgets" / "FrameNotes" / "FrameNotes.qml")
    loose_layout = _addon_file(engine, config / "layouts" / "frame.qml")
    assert _data_path(notes) == str(app_data_path() / "data" / "FrameNotes" / "state.json")
    assert _data_path(loose_layout) == ""
