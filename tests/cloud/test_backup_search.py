# pyright: reportPrivateUsage=false

from pathlib import Path
from typing import Any

import pytest
from PyQt6.QtCore import QObject, pyqtSignal
from PyQt6.QtGui import QGuiApplication

from core.cloud.constants import NO_BACKUP_MATCHES
from core.cloud.ui.cloud import Cloud


class _Call(QObject):
    succeeded = pyqtSignal(object)
    failed = pyqtSignal(object)


class _Server:
    def __init__(self) -> None:
        self.calls: list[tuple[int, str, _Call]] = []

    def list_backups(self, offset: int = 0, search: str = "") -> _Call:
        call = _Call()
        self.calls.append((offset, search, call))
        return call

    def asked(self) -> list[tuple[int, str]]:
        return [(offset, search) for offset, search, _ in self.calls]


def _page(*ids: str, total: int | None = None) -> dict[str, Any]:
    backups = [{"id": snapshot_id, "note": snapshot_id} for snapshot_id in ids]
    return {"backups": backups, "total": len(ids) if total is None else total}


@pytest.fixture
def server(qapp: QGuiApplication, tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> _Server:
    monkeypatch.setenv("LOCALAPPDATA", str(tmp_path))
    return _Server()


@pytest.fixture
def cloud(server: _Server, monkeypatch: pytest.MonkeyPatch) -> Cloud:
    cloud = Cloud()
    monkeypatch.setattr(cloud._api, "list_backups", server.list_backups)
    return cloud


def test_a_search_asks_the_server_once_for_the_text(cloud: Cloud, server: _Server):
    cloud.search("  office ")
    cloud.search("office")

    assert server.asked() == [(0, "office")]


def test_a_reply_to_an_older_search_is_dropped(cloud: Cloud, server: _Server):
    cloud.search("a")
    cloud.search("ab")

    server.calls[0][2].succeeded.emit(_page("old"))
    assert cloud._backups.rowCount() == 0

    server.calls[1][2].succeeded.emit(_page("new"))
    assert cloud._backups.rowCount() == 1


def test_no_match_says_so(cloud: Cloud, server: _Server):
    cloud.search("nothing like this")
    server.calls[-1][2].succeeded.emit(_page())

    assert cloud.emptyMessage == NO_BACKUP_MATCHES


def test_more_pages_keep_the_search(cloud: Cloud, server: _Server):
    cloud.search("office")
    server.calls[-1][2].succeeded.emit(_page("one", "two", total=3))

    cloud.loadMore()

    assert server.asked()[-1] == (2, "office")
