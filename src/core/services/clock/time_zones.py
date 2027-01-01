import logging
from functools import cache
from unicodedata import combining, normalize

from PyQt6.QtCore import QByteArray, QDateTime, QLocale, QObject, QTimeZone, pyqtProperty, pyqtSignal, pyqtSlot

from core.services.clock.cities import CITIES, SavedCities


def _strip_accents(text: str) -> str:
    return "".join(char for char in normalize("NFD", text) if not combining(char))


@cache
def _plain_cities() -> dict[str, tuple[str, str]]:
    return {name: (_strip_accents(name.lower()), zone.lower()) for name, zone in CITIES.items()}


@cache
def _locale(name: str) -> QLocale:
    return QLocale(name) if name else QLocale()


class TimeZones(QObject):
    changed = pyqtSignal()

    def __init__(self, parent: QObject | None = None):
        super().__init__(parent)
        self._reported: set[str] = set()
        self._zones: dict[str, QTimeZone | None] = {}
        self._saved = SavedCities.instance()
        self._saved.changed.connect(self.changed)

    @pyqtProperty("QVariantList", notify=changed)
    def cities(self) -> list[dict[str, str]]:
        return [{"name": name, "zone": CITIES[name]} for name in self._saved.names]

    @pyqtProperty(str, notify=changed)
    def shownCity(self) -> str:
        return self._saved.shown

    def _zone(self, name: str) -> QTimeZone | None:
        if name in ("", "local"):
            return None
        if name in self._zones:
            return self._zones[name]
        zone = QTimeZone(QByteArray(name.encode()))
        if zone.isValid():
            self._zones[name] = zone
            return zone
        self._zones[name] = None
        if name not in self._reported:
            self._reported.add(name)
            logging.warning("Unknown time zone '%s', showing local time instead", name)
        return None

    @pyqtSlot(str, str, str, result="QString")
    def format(self, zone: str, pattern: str, locale: str) -> str:
        now = QDateTime.currentDateTime()
        if (time_zone := self._zone(zone)) is not None:
            now = now.toTimeZone(time_zone)
        return _locale(locale).toString(now, pattern)

    @pyqtSlot(str, result="int")
    def minutesAhead(self, zone: str) -> int:
        now = QDateTime.currentDateTime()
        time_zone = self._zone(zone)
        return (now.toTimeZone(time_zone).offsetFromUtc() - now.offsetFromUtc()) // 60 if time_zone else 0

    @pyqtSlot(str, result="QVariantList")
    def findCities(self, text: str) -> list[dict[str, str]]:
        text = _strip_accents(text.strip().lower())
        plain_cities = _plain_cities()
        names = [
            name for name, (plain_name, plain_zone) in plain_cities.items() if text in plain_name or text in plain_zone
        ]
        # Names that start with the text come first
        names.sort(key=lambda name: (not plain_cities[name][0].startswith(text), name))
        return [{"name": name, "zone": CITIES[name]} for name in names]

    @pyqtSlot(str)
    def addCity(self, name: str) -> None:
        self._saved.add(name)

    @pyqtSlot(str)
    def removeCity(self, name: str) -> None:
        self._saved.remove(name)

    @pyqtSlot(str)
    def showCity(self, name: str) -> None:
        self._saved.show(name)
