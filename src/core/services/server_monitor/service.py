import logging
from dataclasses import dataclass, replace
from threading import Event
from typing import Any, ClassVar

from PyQt6.QtCore import QDateTime, QObject, pyqtProperty, pyqtSignal, pyqtSlot
from winrt.windows.networking.connectivity import NetworkConnectivityLevel, NetworkInformation

from core.app.windows.toast import ToastNotifier
from core.services.server_monitor.servers import SavedServers, Server, parse_servers
from core.services.server_monitor.worker import ServerStatus, build_url, check_server
from core.utils.feed import Feed
from core.utils.worker import run_in_worker
from settings import APP_ICON_TRANSPARENT

logger = logging.getLogger("server_monitor")


@dataclass(frozen=True)
class ServerSettings:
    servers: tuple[Server, ...]
    ssl_verify: bool
    ssl_check: bool
    timeout: int
    interval: int
    ssl_warning: int
    notify_offline: bool
    notify_ssl: bool


class ServerResult(ServerStatus):
    saved: bool


@dataclass
class CheckResult:
    # By URL
    statuses: dict[str, ServerStatus]
    disconnected: bool


def _network_disconnected() -> bool:
    try:
        return all(
            profile.get_network_connectivity_level() == NetworkConnectivityLevel.NONE
            for profile in NetworkInformation.get_connection_profiles()
        )
    except OSError, RuntimeError:
        logger.warning("Could not read Windows network connectivity", exc_info=True)
        return False


def _check(servers: tuple[Server, ...], settings: ServerSettings, stopped: Event) -> CheckResult:
    statuses: dict[str, ServerStatus] = {}
    for server in servers:
        if stopped.is_set():
            return CheckResult(statuses, False)
        statuses[server.url] = check_server(
            server.name, server.url, settings.ssl_verify, settings.ssl_check, settings.timeout
        )

    # A failed request alone cannot distinguish a down server from a disconnected PC.
    disconnected = (
        settings.notify_offline
        and not stopped.is_set()
        and all(status["response_code"] is None for status in statuses.values())
        and _network_disconnected()
    )
    return CheckResult(statuses, disconnected)


class ServerCheckFeed(Feed[ServerSettings]):
    _feeds: ClassVar[dict[Any, Any]] = {}

    def __init__(self, key: ServerSettings) -> None:
        super().__init__(key)
        self.statuses: dict[str, ServerStatus] = {}
        self.updated = QDateTime()
        self._stopped = Event()
        self._timer.start(0)

    @property
    def results(self) -> list[ServerResult]:
        return [
            {**self.statuses[server.url], "name": server.name, "saved": server.saved}
            for server in self.key.servers
            if server.url in self.statuses
        ]

    def _user_destroyed(self) -> None:
        if self._users == 1:
            self._stopped.set()
        super()._user_destroyed()

    def continue_from(self, other: ServerCheckFeed) -> None:
        """Takes the results of the list before a change and checks only the rest."""
        self.statuses, self.updated = dict(other.statuses), other.updated
        rest = tuple(server for server in self.key.servers if server.url not in self.statuses)
        if rest:
            self._check_servers(rest)
        else:
            self._timer.start(self.key.interval * 1000)

    @pyqtSlot()
    def fetch(self) -> None:
        self._check_servers(self.key.servers)

    def _check_servers(self, servers: tuple[Server, ...]) -> None:
        if self.loading or self._stopped.is_set():
            return
        self._timer.stop()
        self.loading = True
        self.error = ""
        self.changed.emit()
        key, stopped = self.key, self._stopped
        run_in_worker(lambda: _check(servers, key, stopped), self._receive, "Could not check servers.")

    def _receive(self, result: object, error: str) -> None:
        if self._stopped.is_set():
            return
        self.loading = False
        self.error = error
        self._timer.start(self.key.interval * 1000)
        if isinstance(result, CheckResult):
            self.statuses |= result.statuses
            self.updated = QDateTime.currentDateTime()
            self._notify(result)
        self.changed.emit()

    def _notify(self, result: CheckResult) -> None:
        checked = [server for server in self.results if server["url"] in result.statuses]
        offline = sum(server["status"] == "Offline" for server in checked)
        messages: list[str] = []
        if self.key.notify_offline and offline and not result.disconnected:
            messages.append(f"{offline} server(s) are offline")
        if self.key.notify_ssl and any(
            (days := server["ssl"]) is not None and days < self.key.ssl_warning for server in checked
        ):
            messages.append("Some servers have SSL certificates expiring soon")
        if messages:
            try:
                toaster = ToastNotifier()
                icon = APP_ICON_TRANSPARENT
                for message in messages:
                    toaster.show(icon, "Server Monitor", message)
            except OSError, RuntimeError:
                logger.warning("Could not show Server Monitor notification", exc_info=True)


class ServerChecks(QObject):
    changed = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._feed: ServerCheckFeed | None = None
        self._settings: ServerSettings | None = None
        self._saved = SavedServers.instance()
        self._saved.changed.connect(self._on_saved_changed)

    @pyqtProperty("QVariantList", notify=changed)
    def results(self) -> list[ServerResult]:
        return self._feed.results if self._feed else []

    @pyqtProperty(bool, notify=changed)
    def loading(self) -> bool:
        return self._feed.loading if self._feed else False

    @pyqtProperty(bool, notify=changed)
    def configured(self) -> bool:
        return self._feed is not None

    @pyqtProperty(str, notify=changed)
    def error(self) -> str:
        return self._feed.error if self._feed else ""

    @pyqtProperty(QDateTime, notify=changed)
    def updated(self) -> QDateTime:
        return self._feed.updated if self._feed else QDateTime()

    @pyqtSlot("QVariantList", bool, bool, int, int, int, bool, bool)
    def configure(
        self,
        servers: list[Any],
        ssl_verify: bool,
        ssl_check: bool,
        timeout: int,
        interval: int,
        ssl_warning: int,
        notify_offline: bool,
        notify_ssl: bool,
    ) -> None:
        self._settings = ServerSettings(
            tuple(parse_servers(servers, ssl_check)),
            ssl_verify,
            ssl_check,
            max(1, min(timeout, 30)),
            max(10, min(interval, 36000)),
            max(1, min(ssl_warning, 365)),
            notify_offline,
            notify_ssl,
        )
        self._join_feed(self._settings)

    @pyqtSlot()
    def _on_saved_changed(self) -> None:
        if self._settings is not None:
            self._join_feed(self._settings, keep_results=True)

    def _join_feed(self, settings: ServerSettings, keep_results: bool = False) -> None:
        key = replace(settings, servers=(*settings.servers, *self._saved.servers))
        old = self._feed
        if old is not None:
            if old.key == key:
                return
            old.changed.disconnect(self.changed)
            old.leave(self)
        self._feed = ServerCheckFeed.join(key, self) if key.servers else None
        if self._feed is not None:
            if keep_results and old is not None:
                self._feed.continue_from(old)
            self._feed.changed.connect(self.changed)
        self.changed.emit()

    @pyqtSlot(str, str, str, str)
    def saveServer(self, old_url: str, old_name: str, url: str, name: str) -> None:
        if self._settings is None or not url.strip():
            return
        url = build_url(url, self._settings.ssl_check)
        self._saved.save(Server(old_name, old_url, saved=True), Server(name.strip() or url, url, saved=True))

    @pyqtSlot(str, str)
    def removeServer(self, url: str, name: str) -> None:
        self._saved.remove(Server(name, url, saved=True))

    @pyqtSlot()
    def refresh(self) -> None:
        if self._feed is not None:
            self._feed.fetch()
