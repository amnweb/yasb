"""Network feed & market ticker services built on core.utils.http_utils."""

from __future__ import annotations

import http.client
import json
import urllib.error
import urllib.request
from typing import Any
from xml.etree import ElementTree

from PyQt6 import sip
from PyQt6.QtCore import QObject, QTimer, pyqtProperty, pyqtSignal, pyqtSlot

from core.utils.http_utils import is_valid_http_url, ssl_context
from core.utils.qml import qml_property
from core.utils.worker import run_in_worker

_MAX_FEED_BYTES = 1024 * 1024
_USER_AGENT = "yasb-community-widget/1.0"


def _read_bounded_text(url: str, max_bytes: int = _MAX_FEED_BYTES) -> str:
    if not is_valid_http_url(url, allow_http_remote=False):
        raise ValueError(f"Unsupported URL scheme or host: {url}")
    req = urllib.request.Request(url, headers={"User-Agent": _USER_AGENT})
    with urllib.request.urlopen(req, timeout=10, context=ssl_context()) as resp:
        raw = resp.read(max_bytes + 1)
    if len(raw) > max_bytes:
        raise ValueError("Response too large")
    return raw.decode("utf-8", errors="replace")


def parse_feed_xml(xml_text: str, max_items: int = 10) -> list[dict[str, str]]:
    """Parse RSS 2.0 or Atom feed XML after rejecting DTD/entity declarations."""
    head = xml_text[:2048].upper()
    if "<!DOCTYPE" in head or "<!ENTITY" in head:
        raise ValueError("DTD declarations are not allowed in feed XML")
    root = ElementTree.fromstring(xml_text)
    items: list[dict[str, str]] = []

    # RSS 2.0 <channel>/<item>
    for item in root.findall(".//item")[:max_items]:
        title = (item.findtext("title") or "").strip()
        link = (item.findtext("link") or "").strip()
        pub = (item.findtext("pubDate") or "").strip()
        if title:
            items.append(
                {
                    "title": title,
                    "link": link if is_valid_http_url(link, allow_http_remote=True) else "",
                    "published": pub,
                }
            )
    if items:
        return items

    # Atom <entry> (namespaced or plain)
    for elem in root.iter():
        if elem.tag.rsplit("}", 1)[-1] != "entry":
            continue
        title = ""
        link = ""
        pub = ""
        for child in elem:
            local = child.tag.rsplit("}", 1)[-1]
            if local == "title" and child.text:
                title = child.text.strip()
            elif local == "link" and not link:
                href = child.attrib.get("href") or (child.text or "")
                href = href.strip()
                if is_valid_http_url(href, allow_http_remote=True):
                    link = href
            elif local in ("updated", "published") and child.text and not pub:
                pub = child.text.strip()
        if title:
            items.append({"title": title, "link": link, "published": pub})
            if len(items) >= max_items:
                break
    return items


class RssFeedService(QObject):
    """Fetches RSS/Atom headlines off the GUI thread on an interval."""

    dataChanged = pyqtSignal()
    settingsChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._feeds: list[str] = []
        self._refresh_minutes = 30
        self._max_items = 10
        self._active = True
        self._loading = False
        self._error = ""
        self._items: list[dict[str, str]] = []
        self._timer = QTimer(self)
        self._timer.timeout.connect(self.refresh)

    @qml_property("QVariantList", notify=dataChanged)
    def items(self) -> list[dict[str, str]]:
        return self._items

    @qml_property(bool, notify=dataChanged)
    def loading(self) -> bool:
        return self._loading

    @qml_property(str, notify=dataChanged)
    def error(self) -> str:
        return self._error

    @pyqtProperty("QVariantList", notify=settingsChanged)
    def feeds(self) -> list[str]:
        return self._feeds

    @feeds.setter
    def feeds(self, value: list[Any]) -> None:
        cleaned = [str(x).strip() for x in (value or []) if isinstance(x, str) and str(x).strip()]
        if cleaned != self._feeds:
            self._feeds = cleaned
            self.settingsChanged.emit()
            if self._active and cleaned:
                self.refresh()
                self._timer.start(self._refresh_minutes * 60_000)
            else:
                self._timer.stop()

    @pyqtProperty(int, notify=settingsChanged)
    def refreshMinutes(self) -> int:
        return self._refresh_minutes

    @refreshMinutes.setter
    def refreshMinutes(self, value: int) -> None:
        clamped = max(5, min(1440, int(value)))
        if clamped != self._refresh_minutes:
            self._refresh_minutes = clamped
            self.settingsChanged.emit()
            if self._active and self._feeds:
                self._timer.start(clamped * 60_000)

    @pyqtProperty(int, notify=settingsChanged)
    def maxItemsPerFeed(self) -> int:
        return self._max_items

    @maxItemsPerFeed.setter
    def maxItemsPerFeed(self, value: int) -> None:
        clamped = max(1, min(50, int(value)))
        if clamped != self._max_items:
            self._max_items = clamped
            self.settingsChanged.emit()

    @pyqtProperty(bool, notify=settingsChanged)
    def active(self) -> bool:
        return self._active

    @active.setter
    def active(self, value: bool) -> None:
        val = bool(value)
        if val != self._active:
            self._active = val
            self.settingsChanged.emit()
            if val and self._feeds:
                self._timer.start(self._refresh_minutes * 60_000)
            else:
                self._timer.stop()

    @pyqtSlot()
    def refresh(self) -> None:
        if self._loading or not self._feeds:
            return
        feeds = list(self._feeds)
        max_items = self._max_items
        self._loading = True
        self._error = ""
        self.dataChanged.emit()

        def _fetch_all() -> list[dict[str, str]]:
            merged: list[dict[str, str]] = []
            for url in feeds:
                xml_text = _read_bounded_text(url)
                for entry in parse_feed_xml(xml_text, max_items=max_items):
                    merged.append({**entry, "source": url})
            return merged

        run_in_worker(_fetch_all, self._on_done, "Failed to fetch RSS feeds")

    def _on_done(self, result: object, error: str) -> None:
        if sip.isdeleted(self):
            return
        self._loading = False
        self._error = error
        if not error and isinstance(result, list):
            self._items = result
        self.dataChanged.emit()


def parse_coingecko_spot(payload: dict[str, Any], symbol: str, currency: str) -> dict[str, Any] | None:
    """Extract normalized quote from CoinGecko /simple/price JSON response."""
    cur_lower = currency.lower()
    change_key = f"{cur_lower}_24h_change"
    for _coin_id, info in payload.items():
        if isinstance(info, dict) and cur_lower in info:
            price = float(info[cur_lower])
            change = float(info.get(change_key, 0.0) or 0.0)
            return {"symbol": symbol, "price": price, "changePercent": round(change, 2)}
    return None


class MarketTickerService(QObject):
    """Fetches public stock/crypto prices over HTTPS off the GUI thread."""

    dataChanged = pyqtSignal()
    settingsChanged = pyqtSignal()

    _COINGECKO_IDS = {
        "BTC-USD": "bitcoin",
        "ETH-USD": "ethereum",
        "SOL-USD": "solana",
        "DOGE-USD": "dogecoin",
    }

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._symbols: list[str] = ["BTC-USD", "ETH-USD"]
        self._currency = "USD"
        self._refresh_seconds = 60
        self._active = True
        self._loading = False
        self._error = ""
        self._quotes: list[dict[str, Any]] = []
        self._timer = QTimer(self)
        self._timer.timeout.connect(self.refresh)

    @qml_property("QVariantList", notify=dataChanged)
    def quotes(self) -> list[dict[str, Any]]:
        return self._quotes

    @qml_property(bool, notify=dataChanged)
    def loading(self) -> bool:
        return self._loading

    @qml_property(str, notify=dataChanged)
    def error(self) -> str:
        return self._error

    @pyqtProperty("QVariantList", notify=settingsChanged)
    def symbols(self) -> list[str]:
        return self._symbols

    @symbols.setter
    def symbols(self, value: list[Any]) -> None:
        cleaned = [str(s).strip().upper() for s in (value or []) if isinstance(s, str) and str(s).strip()]
        if cleaned != self._symbols:
            self._symbols = cleaned
            self.settingsChanged.emit()
            if self._active and cleaned:
                self.refresh()
                self._timer.start(self._refresh_seconds * 1000)

    @pyqtProperty(str, notify=settingsChanged)
    def currency(self) -> str:
        return self._currency

    @currency.setter
    def currency(self, value: str) -> None:
        cleaned = (value or "USD").strip().upper()[:6]
        if cleaned != self._currency:
            self._currency = cleaned
            self.settingsChanged.emit()

    @pyqtProperty(int, notify=settingsChanged)
    def refreshSeconds(self) -> int:
        return self._refresh_seconds

    @refreshSeconds.setter
    def refreshSeconds(self, value: int) -> None:
        clamped = max(15, min(3600, int(value)))
        if clamped != self._refresh_seconds:
            self._refresh_seconds = clamped
            self.settingsChanged.emit()
            if self._active and self._symbols:
                self._timer.start(clamped * 1000)

    @pyqtProperty(bool, notify=settingsChanged)
    def active(self) -> bool:
        return self._active

    @active.setter
    def active(self, value: bool) -> None:
        val = bool(value)
        if val != self._active:
            self._active = val
            self.settingsChanged.emit()
            if val and self._symbols:
                self._timer.start(self._refresh_seconds * 1000)
            else:
                self._timer.stop()

    @pyqtSlot()
    def refresh(self) -> None:
        if self._loading or not self._symbols:
            return
        symbols = list(self._symbols)
        currency = self._currency
        self._loading = True
        self._error = ""
        self.dataChanged.emit()

        def _fetch() -> list[dict[str, Any]]:
            out: list[dict[str, Any]] = []
            crypto = [s for s in symbols if s in self._COINGECKO_IDS]
            if crypto:
                ids = ",".join(self._COINGECKO_IDS[s] for s in crypto)
                cur = currency.lower()
                url = f"https://api.coingecko.com/api/v3/simple/price?ids={ids}&vs_currencies={cur}&include_24hr_change=true"
                try:
                    data = json.loads(_read_bounded_text(url, max_bytes=262_144))
                    for sym in crypto:
                        cid = self._COINGECKO_IDS[sym]
                        if cid in data and isinstance(data[cid], dict):
                            price = float(data[cid].get(cur, 0.0) or 0.0)
                            chg = float(data[cid].get(f"{cur}_24h_change", 0.0) or 0.0)
                            out.append({"symbol": sym, "price": price, "changePercent": round(chg, 2)})
                except urllib.error.URLError, http.client.HTTPException, OSError, ValueError:
                    pass
            for sym in symbols:
                if sym in self._COINGECKO_IDS:
                    continue
                safe_sym = urllib.request.quote(sym, safe=".-^=")
                url = f"https://query1.finance.yahoo.com/v8/finance/chart/{safe_sym}?range=1d&interval=1d"
                try:
                    data = json.loads(_read_bounded_text(url, max_bytes=262_144))
                    meta = data["chart"]["result"][0]["meta"]
                    price = float(meta["regularMarketPrice"])
                    prev = float(meta.get("chartPreviousClose") or price)
                    pct = ((price - prev) / prev * 100.0) if prev else 0.0
                    out.append({"symbol": sym, "price": price, "changePercent": round(pct, 2)})
                except urllib.error.URLError, http.client.HTTPException, OSError, ValueError, KeyError, IndexError:
                    continue
            return out

        run_in_worker(_fetch, self._on_done, "Failed to fetch market quotes")

    def _on_done(self, result: object, error: str) -> None:
        if sip.isdeleted(self):
            return
        self._loading = False
        self._error = error
        if not error and isinstance(result, list):
            self._quotes = result
        self.dataChanged.emit()
