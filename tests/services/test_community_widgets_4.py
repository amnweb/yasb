# pyright: reportPrivateUsage=false

from functools import cache
from pathlib import Path

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QUrl
from PyQt6.QtQml import QJSValue, QQmlComponent, QQmlEngine, QQmlError
from PyQt6.QtQuick import QQuickItem

from core.qml_types import register_qml_types
from core.services.community.net_feeds import parse_coingecko_spot, parse_feed_xml
from core.services.process.process import Process
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item

WIDGETS_DIR = Path(__file__).resolve().parents[2] / "src" / "core" / "qml" / "Yasb" / "Widgets"


@cache
def _register_qml() -> None:
    register_qml_types()


def _load_widget(name: str, engine: QQmlEngine) -> tuple[QQuickItem, list[str]]:
    _register_qml()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []

    def _collect(errors: list[QQmlError]) -> None:
        warnings.extend(err.toString() for err in errors)

    engine.warnings.connect(_collect)
    qml_path = WIDGETS_DIR / name / f"{name}.qml"
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(qml_path)))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [err.toString() for err in component.errors()]
    return widget, warnings


def test_parse_feed_xml_rss_atom_and_dtd_rejection() -> None:
    rss_xml = """<?xml version="1.0" encoding="UTF-8"?>
    <rss version="2.0">
      <channel>
        <title>Example Feed</title>
        <item>
          <title>First Story</title>
          <link>https://example.com/1</link>
          <pubDate>Mon, 01 Jan 2027 10:00:00 GMT</pubDate>
        </item>
        <item>
          <title>Unsafe Link</title>
          <link>javascript:alert(1)</link>
          <pubDate>Mon, 01 Jan 2027 11:00:00 GMT</pubDate>
        </item>
      </channel>
    </rss>"""
    rss_items = parse_feed_xml(rss_xml, max_items=5)
    assert len(rss_items) == 2
    assert rss_items[0]["title"] == "First Story"
    assert rss_items[0]["link"] == "https://example.com/1"
    assert rss_items[0]["published"] == "Mon, 01 Jan 2027 10:00:00 GMT"
    assert rss_items[1]["link"] == ""

    atom_xml = """<?xml version="1.0" encoding="UTF-8"?>
    <feed xmlns="http://www.w3.org/2005/Atom">
      <title>Atom Feed</title>
      <entry>
        <title>Atom Entry</title>
        <link href="https://example.com/atom-1" />
        <updated>2027-01-01T12:00:00Z</updated>
      </entry>
    </feed>"""
    atom_items = parse_feed_xml(atom_xml, max_items=5)
    assert len(atom_items) == 1
    assert atom_items[0] == {
        "title": "Atom Entry",
        "link": "https://example.com/atom-1",
        "published": "2027-01-01T12:00:00Z",
    }

    dtd_xml = """<?xml version="1.0"?>
    <!DOCTYPE foo [<!ENTITY xxe SYSTEM "file:///etc/passwd">]>
    <rss version="2.0"><channel><item><title>&xxe;</title></item></channel></rss>"""
    with pytest.raises(ValueError, match="DTD"):
        parse_feed_xml(dtd_xml)


def test_parse_coingecko_spot() -> None:
    payload = {"bitcoin": {"usd": 95432.5, "usd_24h_change": 2.3456}}
    quote = parse_coingecko_spot(payload, "BTC-USD", "USD")
    assert quote == {"symbol": "BTC-USD", "price": 95432.5, "changePercent": 2.35}

    assert parse_coingecko_spot({"bitcoin": {"eur": 88000}}, "BTC-USD", "USD") is None
    assert parse_coingecko_spot({}, "BTC-USD", "USD") is None


@pytest.mark.parametrize(
    "widget_name",
    ["WorldClocks", "PrayerTimes", "RssTicker", "MarketTicker", "ContainerStatus"],
)
def test_batch4_widgets_load_with_bar(
    qml_engine: QQmlEngine,
    tmp_path: Path,
    monkeypatch: pytest.MonkeyPatch,
    widget_name: str,
) -> None:
    monkeypatch.setenv("LOCALAPPDATA", str(tmp_path / "localappdata"))
    widget, warnings = _load_widget(widget_name, qml_engine)
    try:
        label = find_item(widget, "label")
        assert label is not None
        assert not [w for w in warnings if "TypeError" in w or "ReferenceError" in w]
    finally:
        sip.delete(widget)


def _to_list(value: object) -> list[dict[str, object]]:
    if isinstance(value, QJSValue):
        value = value.toVariant()
    assert isinstance(value, list)
    return value


def test_world_clocks_computes_entries(qml_engine: QQmlEngine) -> None:
    widget, warnings = _load_widget("WorldClocks", qml_engine)
    try:
        entries = _to_list(widget.property("zoneEntries"))
        assert len(entries) == 4
        assert widget.property("primaryLabel")
        assert all(item["time"] and item["label"] for item in entries)
        widget.setProperty("hourShift", 3)
        widget.refreshClocks()
        assert len(_to_list(widget.property("zoneEntries"))) == 4
        assert not warnings
    finally:
        sip.delete(widget)


@pytest.mark.parametrize("method", ["MWL", "ISNA", "Egypt", "Makkah", "Karachi"])
def test_prayer_times_computes_schedule(qml_engine: QQmlEngine, method: str) -> None:
    widget, warnings = _load_widget("PrayerTimes", qml_engine)
    try:
        settings = widget.property("settings")
        settings.setProperty("method", method)
        widget.computeSchedule()
        schedule = _to_list(widget.property("schedule"))
        assert len(schedule) == 6
        assert [row["name"] for row in schedule] == ["Fajr", "Sunrise", "Dhuhr", "Asr", "Maghrib", "Isha"]
        assert all(row["formatted"] for row in schedule)
        assert widget.property("nextPrayerName") in {"Fajr", "Dhuhr", "Asr", "Maghrib", "Isha"}
        assert widget.property("countdownText")
        assert not warnings
    finally:
        sip.delete(widget)


def test_container_status_uses_shell_false_and_parses(qml_engine: QQmlEngine) -> None:
    widget, warnings = _load_widget("ContainerStatus", qml_engine)
    try:
        processes = widget.findChildren(Process)
        assert len(processes) == 2
        assert all(proc.shell is False for proc in processes)

        widget.parseDockerOutput("api|Up 2 hours|running\ndb|Exited (0) 3 days ago|exited\n")
        containers = _to_list(widget.property("dockerContainers"))
        assert len(containers) == 2
        assert widget.property("runningDockerCount") == 1

        widget.parseWslOutput("Ubuntu\u0000\r\nAlpine\r\n")
        distros = _to_list(widget.property("wslDistros"))
        assert [d["name"] for d in distros] == ["Ubuntu", "Alpine"]
        assert not warnings
    finally:
        sip.delete(widget)
