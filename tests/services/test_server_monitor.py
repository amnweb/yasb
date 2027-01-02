# pyright: reportPrivateUsage=false

import json
import socket
import ssl
import threading
from collections.abc import Iterator
from datetime import UTC, datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QMetaObject, QObject, QPoint, QPointF, Qt, QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem, QQuickWindow
from PyQt6.QtTest import QTest

from core.qml_types import register_qml_types
from core.services.server_monitor import service
from core.services.server_monitor.servers import SERVERS_FILE, SavedServers
from core.services.server_monitor.service import ServerChecks
from core.services.server_monitor.worker import ServerStatus, _cert_not_after, build_url, check_server
from core.utils.system import app_data_path
from core.widget_files import find_widget_file
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait

CERT_UTC_TIME = """-----BEGIN CERTIFICATE-----
MIIBfDCCASOgAwIBAgIUMjrADyaY5iIAU7ePKJABQXd2RKgwCgYIKoZIzj0EAwIw
FDESMBAGA1UEAwwJbG9jYWxob3N0MB4XDTI2MTAyMTE3MDcwMFoXDTM2MTAxODE3
MDcwMFowFDESMBAGA1UEAwwJbG9jYWxob3N0MFkwEwYHKoZIzj0CAQYIKoZIzj0D
AQcDQgAE03uMq90gjUVPQKYlT6ca3qE3USJ1mGM9EzKQZo+Djv6UZ5gZfaS7fERS
BAydVize0ZCdgbhdzNPBn7EPNvtZb6NTMFEwHQYDVR0OBBYEFNJHOjUWeNF/5KOq
HNbLdEdjIvNHMB8GA1UdIwQYMBaAFNJHOjUWeNF/5KOqHNbLdEdjIvNHMA8GA1Ud
EwEB/wQFMAMBAf8wCgYIKoZIzj0EAwIDRwAwRAIgSHBY2PgSYX0oYck6MLMw8LnN
lZGeyDXHHHJrKIZIbV8CICWvOjsmoY8SI+WR+nCm8BDf9/VDWMUx9d7vMjMjAwVm
-----END CERTIFICATE-----
"""

CERT_UTC_TIME_KEY = """-----BEGIN PRIVATE KEY-----
MIGHAgEAMBMGByqGSM49AgEGCCqGSM49AwEHBG0wawIBAQQg05RNDNGQqQt4DGUy
XR3QIsUyfXVXAdVmoKIKzKrGkvChRANCAATTe4yr3SCNRU9ApiVPpxreoTdRInWY
Yz0TMpBmj4OO/pRnmBl9pLt8RFIEDJ1WLN7RkJ2BuF3M08GfsQ82+1lv
-----END PRIVATE KEY-----
"""

CERT_UTC_TIME_EXPIRY = datetime(2036, 10, 18, 17, 7, tzinfo=UTC)

CERT_GENERALIZED_TIME = """-----BEGIN CERTIFICATE-----
MIIBfzCCASWgAwIBAgIUeDWowk2rXmYNzam/yxlviMagL/4wCgYIKoZIzj0EAwIw
FDESMBAGA1UEAwwJbG9jYWxob3N0MCAXDTI2MTAyMTE3MDcwMFoYDzIwNTIxMDI0
MTcwNzAwWjAUMRIwEAYDVQQDDAlsb2NhbGhvc3QwWTATBgcqhkjOPQIBBggqhkjO
PQMBBwNCAASSgx6u597+Q9wK7TmEijx1E/BYiSOlzz73HLyC4l3aVfxLWR5yT095
JD2qyNZNrHUpO39f0Zsho37nt34nPHowo1MwUTAdBgNVHQ4EFgQUdKikJ4vhyKk9
eqtCym/CnctqSsgwHwYDVR0jBBgwFoAUdKikJ4vhyKk9eqtCym/CnctqSsgwDwYD
VR0TAQH/BAUwAwEB/zAKBggqhkjOPQQDAgNIADBFAiATq0IeBAB2Os11gz4hu1N1
Iu+uW8QAIs92WViR/q+wXAIhAK6RiyCaBy1cwy5eokWzUFKTt82YDlyn1yzP0q4a
vaLy
-----END CERTIFICATE-----
"""


class _Handler(BaseHTTPRequestHandler):
    user_agent = ""
    redirect_to = ""

    def do_GET(self) -> None:
        _Handler.user_agent = self.headers.get("User-Agent", "")
        if self.path == "/redirect":
            self.send_response(301)
            self.send_header("Location", _Handler.redirect_to)
        else:
            self.send_response(int(self.path.strip("/") or 200))
        self.end_headers()

    def log_message(self, format: str, *args: object) -> None:
        pass


def _serve(server: ThreadingHTTPServer) -> Iterator[int]:
    threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.01}, daemon=True).start()
    yield server.server_address[1]
    server.shutdown()
    server.server_close()


@pytest.fixture
def http_port() -> Iterator[int]:
    yield from _serve(ThreadingHTTPServer(("127.0.0.1", 0), _Handler))


@pytest.fixture
def https_port(tmp_path: Path) -> Iterator[int]:
    cert = tmp_path / "localhost.pem"
    cert.write_text(CERT_UTC_TIME + CERT_UTC_TIME_KEY)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.minimum_version = ssl.TLSVersion.TLSv1_2
    context.load_cert_chain(cert)
    server = ThreadingHTTPServer(("127.0.0.1", 0), _Handler)
    server.socket = context.wrap_socket(server.socket, server_side=True)
    yield from _serve(server)


@pytest.mark.parametrize(
    ("pem", "expected"),
    [
        (CERT_UTC_TIME, CERT_UTC_TIME_EXPIRY),
        (CERT_GENERALIZED_TIME, datetime(2052, 10, 24, 17, 7, tzinfo=UTC)),
    ],
    ids=["utc_time", "generalized_time"],
)
def test_cert_expiry_is_read_from_raw_certificate(pem: str, expected: datetime):
    assert _cert_not_after(ssl.PEM_cert_to_DER_cert(pem)) == expected


@pytest.mark.parametrize(
    ("server", "ssl_check", "expected"),
    [
        ("example.com", True, "https://example.com"),
        ("example.com", False, "http://example.com"),
        ("example.com:8443", True, "https://example.com:8443"),
        (
            "localhost:8080/health?next=https://example.com",
            False,
            "http://localhost:8080/health?next=https://example.com",
        ),
        ("[::1]:8080/health", False, "http://[::1]:8080/health"),
        ("http://192.168.1.5:8080", True, "http://192.168.1.5:8080"),
        ("https://example.com", False, "https://example.com"),
    ],
)
def test_url_keeps_its_own_scheme(server: str, ssl_check: bool, expected: str):
    assert build_url(server, ssl_check) == expected


@pytest.mark.parametrize(
    ("server", "ssl_check"),
    [
        ("http://127.0.0.1:{port}", True),
        ("127.0.0.1:{port}", False),
    ],
)
def test_http_server_on_custom_port_is_online(http_port: int, server: str, ssl_check: bool):
    status = check_server("Local server", server.format(port=http_port), True, ssl_check, 5)

    assert status["status"] == "Online"
    assert status["response_code"] == 200
    assert status["url"] == f"http://127.0.0.1:{http_port}"
    assert status["ssl"] is None


@pytest.mark.parametrize(("code", "expected"), [(404, "Online"), (500, "Offline")])
def test_only_server_errors_count_as_offline(http_port: int, code: int, expected: str):
    status = check_server("Local server", f"http://127.0.0.1:{http_port}/{code}", True, True, 5)

    assert status["status"] == expected
    assert status["response_code"] == code


def test_closed_port_is_offline():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]

    status = check_server("Local server", f"http://127.0.0.1:{port}", True, True, 1)

    assert status["status"] == "Offline"
    assert status["response_code"] is None


def test_ipv6_loopback_with_a_custom_port():
    class IPv6Server(ThreadingHTTPServer):
        address_family = socket.AF_INET6

    try:
        server = IPv6Server(("::1", 0), _Handler)
    except OSError as exc:
        pytest.skip(f"IPv6 loopback is unavailable: {exc}")

    for port in _serve(server):
        status = check_server("Local server", f"http://[::1]:{port}/200", True, True, 2)
        assert status["status"] == "Online"
        assert status["response_code"] == 200


def test_request_does_not_send_python_user_agent(http_port: int):
    check_server("Local server", f"http://127.0.0.1:{http_port}", True, True, 5)

    assert _Handler.user_agent
    assert not _Handler.user_agent.startswith("Python-urllib")


def test_self_signed_cert_shows_ssl_days_without_verify(https_port: int):
    status = check_server("Local server", f"127.0.0.1:{https_port}", False, True, 5)

    assert status["status"] == "Online"
    assert status["url"] == f"https://127.0.0.1:{https_port}"
    assert status["ssl"] == (CERT_UTC_TIME_EXPIRY - datetime.now(UTC)).days


def test_self_signed_cert_is_offline_with_verify(https_port: int):
    status = check_server("Local server", f"127.0.0.1:{https_port}", True, True, 5)

    assert status["status"] == "Offline"
    assert status["ssl"] is None


def test_ssl_check_off_skips_ssl_days(https_port: int):
    status = check_server("Local server", f"https://127.0.0.1:{https_port}", False, False, 5)

    assert status["status"] == "Online"
    assert status["ssl"] is None


def test_http_url_redirected_to_https_skips_ssl_days(http_port: int, https_port: int):
    _Handler.redirect_to = f"https://127.0.0.1:{https_port}/"

    status = check_server("Local server", f"http://127.0.0.1:{http_port}/redirect", False, True, 5)

    assert status["status"] == "Online"
    assert status["response_code"] == 200
    assert status["ssl"] is None


def test_qml_widgets_share_checks_and_offline_toasts(
    qapp: QGuiApplication, http_port: int, monkeypatch: pytest.MonkeyPatch
):
    messages: list[str] = []
    threads: list[int] = []
    main_thread = threading.get_ident()
    check_started = threading.Event()
    resume_check = threading.Event()

    class Toast:
        def show(self, _icon: str, title: str, message: str) -> None:
            assert title == "Server Monitor"
            assert threading.get_ident() == main_thread
            messages.append(message)

    def check(name: str, url: str, ssl_verify: bool, ssl_check: bool, timeout: int):
        threads.append(threading.get_ident())
        check_started.set()
        if not resume_check.wait(5):
            raise RuntimeError("Test timed out waiting to resume the check")
        return check_server(name, url, ssl_verify, ssl_check, timeout)

    monkeypatch.setattr(service, "ToastNotifier", Toast)
    monkeypatch.setattr(service, "check_server", check)
    monkeypatch.setattr(service, "_network_disconnected", lambda: True)
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    path = find_widget_file("ServerMonitor")
    assert path is not None
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(path)))
    options: dict[str, Any] = {
        "servers": [
            {"name": "Invalid port", "url": "http://localhost:invalid"},
            {"name": "Local server", "url": f"http://localhost:{http_port}"},
            f"http://127.0.0.1:{http_port}/500",
            {"name": "The same", "url": f"http://127.0.0.1:{http_port}/500"},
        ],
        "notifyOffline": True,
        "timeout": 1,
    }

    def create() -> QQuickItem:
        widget = create_with_bar(component)
        assert isinstance(widget, QQuickItem), [error.toString() for error in component.errors()]
        # Before the widget configures its checks, which it leaves to Qt.callLater
        settings = widget.property("settings")
        for name, value in options.items():
            settings.setProperty(name, value)
        return widget

    first = create()
    second = create()
    try:
        for _ in range(100):
            if check_started.is_set():
                break
            wait(20)
        assert check_started.is_set()
        popup = first.findChild(QObject, "menu")
        assert popup is not None and popup.property("reveal") == 0
        QMetaObject.invokeMethod(first, "togglePopup")
        wait(220)
        assert popup.property("reveal") == 1
        window = next(
            window for window in qapp.topLevelWindows() if window.title() == "Server Monitor" and window.isVisible()
        )
        assert isinstance(window, QQuickWindow)
        content = window.contentItem()
        assert content is not None
        loading_bar = find_item(content, "loadingBar")
        assert loading_bar is not None and loading_bar.isVisible()

        resume_check.set()
        for _ in range(250):
            if first.property("results") and second.property("results"):
                break
            wait(20)
        assert first.property("summary") == "1 online · 3 offline", first.property("results")
        assert second.property("summary") == first.property("summary")
        assert len(threads) == 4 and main_thread not in threads
        assert messages == ["3 server(s) are offline"]
        assert not loading_bar.isVisible()
        row = find_item(content, "serverRow1")
        assert row is not None and row.height() > 0
        checked = find_item(content, "checked")
        assert checked is not None and checked.property("text").startswith("Checked at ")
        QMetaObject.invokeMethod(first, "togglePopup")
        assert popup.property("closing") and window.isVisible()
        wait(220)
        assert popup.property("reveal") == 0 and not window.isVisible()
    finally:
        resume_check.set()
        sip.delete(first)
        sip.delete(second)


class OnlineServers:
    def __init__(self) -> None:
        self.checked: list[str] = []

    def check(self, name: str, url: str, _ssl_verify: bool, _ssl_check: bool, _timeout: int) -> ServerStatus:
        self.checked.append(url)
        return {"url": url, "name": name, "status": "Online", "response_time": 1, "response_code": 200, "ssl": None}


@pytest.fixture
def checked(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch) -> list[str]:
    app_data_path(SERVERS_FILE).unlink(missing_ok=True)
    monkeypatch.setattr(SavedServers, "_instance", None)
    servers = OnlineServers()
    monkeypatch.setattr(service, "check_server", servers.check)
    return servers.checked


def _start(*servers: object) -> ServerChecks:
    checks = ServerChecks()
    checks.configure(list(servers), True, True, 5, 300, 30, False, False)
    _wait_for_check(checks)
    return checks


def _wait_for_check(checks: QObject) -> None:
    for _ in range(100):
        wait(20)
        if not checks.property("loading"):
            return


def _shown(checks: QObject) -> list[tuple[str, str, bool]]:
    return [(result["name"], result["url"], result["saved"]) for result in checks.property("results")]


def _saved_file() -> list[dict[str, str]]:
    return json.loads(app_data_path(SERVERS_FILE).read_text(encoding="utf-8"))


def test_an_added_server_is_saved_and_shows_on_every_bar(checked: list[str], monkeypatch: pytest.MonkeyPatch):
    router = {"name": "Router", "url": "http://192.168.1.1"}
    first, second = _start(router), _start(router)
    first.saveServer("", "", " example.com ", "")
    assert _shown(first) == [("Router", "http://192.168.1.1", False)]
    _wait_for_check(first)
    shown = [("Router", "http://192.168.1.1", False), ("https://example.com", "https://example.com", True)]
    assert _shown(first) == _shown(second) == shown
    assert checked == ["http://192.168.1.1", "https://example.com"]
    assert _saved_file() == [{"name": "https://example.com", "url": "https://example.com"}]
    monkeypatch.setattr(SavedServers, "_instance", None)
    assert _shown(_start()) == shown[1:]


def test_an_added_server_can_be_changed_and_deleted(checked: list[str]):
    checks = _start()
    for name in ("one", "two"):
        checks.saveServer("", "", f"https://{name}.example", name)
        _wait_for_check(checks)
    checks.saveServer("https://one.example", "one", "https://one.example", "first")
    assert _shown(checks) == [("first", "https://one.example", True), ("two", "https://two.example", True)]
    checks.removeServer("https://two.example", "two")
    wait(50)
    assert checked == ["https://one.example", "https://two.example"]
    assert _saved_file() == [{"name": "first", "url": "https://one.example"}]
    checks.saveServer("https://one.example", "first", "https://new.example", "first")
    _wait_for_check(checks)
    assert _shown(checks) == [("first", "https://new.example", True)]
    checks.removeServer("https://new.example", "first")
    assert not checks.property("configured") and _saved_file() == []


def test_servers_can_have_the_same_address(checked: list[str]):
    a, b = "https://a.example", "https://b.example"
    checks = _start({"name": "Mine", "url": a})
    for url, name in ((a, "A"), (b, "B")):
        checks.saveServer("", "", url, name)
        _wait_for_check(checks)
    checks.saveServer(a, "A", b, "Edited")
    _wait_for_check(checks)
    assert _shown(checks) == [("Mine", a, False), ("Edited", b, True), ("B", b, True)]
    checks.removeServer(b, "Edited")
    assert _shown(checks) == [("Mine", a, False), ("B", b, True)]


def _click(window: QQuickWindow, item: QQuickItem | None) -> None:
    assert item is not None and item.isVisible()
    QTest.mouseClick(window, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, _center(item))  # pyright: ignore[reportCallIssue, reportArgumentType]


def _hover(window: QQuickWindow, item: QQuickItem) -> None:
    QTest.mouseMove(window, _center(item))  # pyright: ignore[reportCallIssue, reportArgumentType]
    wait(50)


def _center(item: QQuickItem) -> QPoint:
    return item.mapToScene(QPointF(item.width() / 2, item.height() / 2)).toPoint()


def test_a_server_is_added_changed_and_deleted_in_the_popup(checked: list[str]):
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(find_widget_file("ServerMonitor"))))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [error.toString() for error in component.errors()]
    try:
        QMetaObject.invokeMethod(widget, "togglePopup")
        wait(250)
        window = next(
            window
            for window in QGuiApplication.topLevelWindows()
            if window.title() == "Server Monitor" and window.isVisible()
        )
        assert isinstance(window, QQuickWindow)
        content = window.contentItem()
        assert content is not None
        url, name, save = (find_item(content, item) for item in ("url", "name", "save"))
        assert url is not None and name is not None and save is not None and not url.isVisible()

        _click(window, find_item(content, "add"))
        wait(50)
        assert url.isVisible() and not save.isEnabled()
        url.setProperty("text", "home.example")
        name.setProperty("text", "Home")
        _click(window, save)
        for _ in range(100):
            if widget.property("results"):
                break
            wait(20)
        assert _shown(widget) == [("Home", "https://home.example", True)] and not url.isVisible()

        wait(50)
        row = find_item(content, "serverRow0")
        assert row is not None
        edit, height = find_item(row, "edit"), row.height()
        assert edit is not None and not edit.isVisible()
        _hover(window, row)
        assert edit.isVisible() and row.height() == height
        _hover(window, edit)
        assert edit.isVisible()
        _click(window, edit)
        wait(50)
        assert (url.property("text"), name.property("text")) == ("https://home.example", "Home")
        _click(window, find_item(content, "remove"))
        wait(50)
        assert _shown(widget) == [] and _saved_file() == [] and not url.isVisible()
    finally:
        sip.delete(widget)


def test_ssl_context_is_reused_per_thread_across_http_and_https(
    http_port: int, https_port: int, monkeypatch: pytest.MonkeyPatch
):
    from core.services.server_monitor import worker as worker_module

    created = 0
    real_create = ssl.create_default_context

    def counting_create(*args: Any, **kwargs: Any) -> ssl.SSLContext:
        nonlocal created
        created += 1
        return real_create(*args, **kwargs)

    worker_module._tls.__dict__.clear()
    monkeypatch.setattr(ssl, "create_default_context", counting_create)

    assert check_server("HTTP", f"http://127.0.0.1:{http_port}", True, True, 5)["status"] == "Online"
    assert check_server("HTTPS1", f"https://127.0.0.1:{https_port}", True, True, 5)["status"] == "Offline"
    assert created == 1

    assert check_server("HTTPS2", f"https://127.0.0.1:{https_port}", False, True, 5)["status"] == "Online"
    assert check_server("HTTPS3", f"https://127.0.0.1:{https_port}", False, True, 5)["status"] == "Online"
    assert created == 2
