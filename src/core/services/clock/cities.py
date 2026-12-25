import json
import logging
from typing import ClassVar

from PyQt6.QtCore import QObject, pyqtSignal

from core.utils.system import app_data_path

CITIES_FILE = "services/clock/cities.json"

# City name and IANA time zone, for Quick Launch's World Clock too
CITIES: dict[str, str] = {
    # Americas - North
    "New York": "America/New_York",
    "Los Angeles": "America/Los_Angeles",
    "Chicago": "America/Chicago",
    "Denver": "America/Denver",
    "Phoenix": "America/Phoenix",
    "Houston": "America/Chicago",
    "Miami": "America/New_York",
    "Seattle": "America/Los_Angeles",
    "San Francisco": "America/Los_Angeles",
    "Boston": "America/New_York",
    "Atlanta": "America/New_York",
    "Dallas": "America/Chicago",
    "Detroit": "America/Detroit",
    "Minneapolis": "America/Chicago",
    "Washington DC": "America/New_York",
    "Philadelphia": "America/New_York",
    "Toronto": "America/Toronto",
    "Montreal": "America/Toronto",
    "Vancouver": "America/Vancouver",
    "Calgary": "America/Edmonton",
    "Edmonton": "America/Edmonton",
    "Ottawa": "America/Toronto",
    "Winnipeg": "America/Winnipeg",
    "Honolulu": "Pacific/Honolulu",
    "Anchorage": "America/Anchorage",
    # Americas - Central & South
    "Mexico City": "America/Mexico_City",
    "Cancun": "America/Cancun",
    "Havana": "America/Havana",
    "Panama City": "America/Panama",
    "San Juan": "America/Puerto_Rico",
    "Kingston": "America/Jamaica",
    "São Paulo": "America/Sao_Paulo",
    "Rio de Janeiro": "America/Sao_Paulo",
    "Buenos Aires": "America/Argentina/Buenos_Aires",
    "Lima": "America/Lima",
    "Bogota": "America/Bogota",
    "Santiago": "America/Santiago",
    "Caracas": "America/Caracas",
    "Quito": "America/Guayaquil",
    "Montevideo": "America/Montevideo",
    "Asuncion": "America/Asuncion",
    "La Paz": "America/La_Paz",
    # Europe - Western
    "London": "Europe/London",
    "Paris": "Europe/Paris",
    "Berlin": "Europe/Berlin",
    "Madrid": "Europe/Madrid",
    "Barcelona": "Europe/Madrid",
    "Rome": "Europe/Rome",
    "Milan": "Europe/Rome",
    "Amsterdam": "Europe/Amsterdam",
    "Brussels": "Europe/Brussels",
    "Zurich": "Europe/Zurich",
    "Geneva": "Europe/Zurich",
    "Vienna": "Europe/Vienna",
    "Lisbon": "Europe/Lisbon",
    "Dublin": "Europe/Dublin",
    "Edinburgh": "Europe/London",
    "Manchester": "Europe/London",
    "Munich": "Europe/Berlin",
    "Frankfurt": "Europe/Berlin",
    "Hamburg": "Europe/Berlin",
    "Luxembourg": "Europe/Luxembourg",
    # Europe - Nordic
    "Stockholm": "Europe/Stockholm",
    "Oslo": "Europe/Oslo",
    "Copenhagen": "Europe/Copenhagen",
    "Helsinki": "Europe/Helsinki",
    "Reykjavik": "Atlantic/Reykjavik",
    # Europe - Eastern
    "Warsaw": "Europe/Warsaw",
    "Prague": "Europe/Prague",
    "Budapest": "Europe/Budapest",
    "Bucharest": "Europe/Bucharest",
    "Sofia": "Europe/Sofia",
    "Belgrade": "Europe/Belgrade",
    "Zagreb": "Europe/Zagreb",
    "Athens": "Europe/Athens",
    "Istanbul": "Europe/Istanbul",
    "Moscow": "Europe/Moscow",
    "Saint Petersburg": "Europe/Moscow",
    "Kyiv": "Europe/Kyiv",
    "Minsk": "Europe/Minsk",
    "Tallinn": "Europe/Tallinn",
    "Riga": "Europe/Riga",
    "Vilnius": "Europe/Vilnius",
    # Asia - East
    "Tokyo": "Asia/Tokyo",
    "Osaka": "Asia/Tokyo",
    "Shanghai": "Asia/Shanghai",
    "Beijing": "Asia/Shanghai",
    "Shenzhen": "Asia/Shanghai",
    "Guangzhou": "Asia/Shanghai",
    "Hong Kong": "Asia/Hong_Kong",
    "Macau": "Asia/Macau",
    "Taipei": "Asia/Taipei",
    "Seoul": "Asia/Seoul",
    "Busan": "Asia/Seoul",
    "Ulaanbaatar": "Asia/Ulaanbaatar",
    # Asia - Southeast
    "Singapore": "Asia/Singapore",
    "Bangkok": "Asia/Bangkok",
    "Jakarta": "Asia/Jakarta",
    "Kuala Lumpur": "Asia/Kuala_Lumpur",
    "Manila": "Asia/Manila",
    "Hanoi": "Asia/Ho_Chi_Minh",
    "Ho Chi Minh": "Asia/Ho_Chi_Minh",
    "Phnom Penh": "Asia/Phnom_Penh",
    "Yangon": "Asia/Yangon",
    # Asia - South
    "Mumbai": "Asia/Kolkata",
    "Delhi": "Asia/Kolkata",
    "Bangalore": "Asia/Kolkata",
    "Kolkata": "Asia/Kolkata",
    "Chennai": "Asia/Kolkata",
    "Hyderabad": "Asia/Kolkata",
    "Karachi": "Asia/Karachi",
    "Lahore": "Asia/Karachi",
    "Islamabad": "Asia/Karachi",
    "Dhaka": "Asia/Dhaka",
    "Colombo": "Asia/Colombo",
    "Kathmandu": "Asia/Kathmandu",
    # Asia - West / Middle East
    "Dubai": "Asia/Dubai",
    "Abu Dhabi": "Asia/Dubai",
    "Riyadh": "Asia/Riyadh",
    "Jeddah": "Asia/Riyadh",
    "Tehran": "Asia/Tehran",
    "Doha": "Asia/Qatar",
    "Kuwait City": "Asia/Kuwait",
    "Muscat": "Asia/Muscat",
    "Bahrain": "Asia/Bahrain",
    "Amman": "Asia/Amman",
    "Beirut": "Asia/Beirut",
    "Baghdad": "Asia/Baghdad",
    "Jerusalem": "Asia/Jerusalem",
    "Tel Aviv": "Asia/Jerusalem",
    "Baku": "Asia/Baku",
    "Tbilisi": "Asia/Tbilisi",
    "Yerevan": "Asia/Yerevan",
    # Asia - Central
    "Tashkent": "Asia/Tashkent",
    "Almaty": "Asia/Almaty",
    "Nur-Sultan": "Asia/Almaty",
    # Oceania
    "Sydney": "Australia/Sydney",
    "Melbourne": "Australia/Melbourne",
    "Brisbane": "Australia/Brisbane",
    "Perth": "Australia/Perth",
    "Adelaide": "Australia/Adelaide",
    "Darwin": "Australia/Darwin",
    "Hobart": "Australia/Hobart",
    "Auckland": "Pacific/Auckland",
    "Wellington": "Pacific/Auckland",
    "Fiji": "Pacific/Fiji",
    "Guam": "Pacific/Guam",
    "Samoa": "Pacific/Apia",
    # Africa
    "Cairo": "Africa/Cairo",
    "Lagos": "Africa/Lagos",
    "Nairobi": "Africa/Nairobi",
    "Johannesburg": "Africa/Johannesburg",
    "Cape Town": "Africa/Johannesburg",
    "Casablanca": "Africa/Casablanca",
    "Accra": "Africa/Accra",
    "Addis Ababa": "Africa/Addis_Ababa",
    "Dar es Salaam": "Africa/Dar_es_Salaam",
    "Kinshasa": "Africa/Kinshasa",
    "Algiers": "Africa/Algiers",
    "Tunis": "Africa/Tunis",
    "Khartoum": "Africa/Khartoum",
    "Dakar": "Africa/Dakar",
    "Kampala": "Africa/Kampala",
    # Special
    "UTC": "UTC",
}


class SavedCities(QObject):
    changed = pyqtSignal()

    _instance: ClassVar[SavedCities | None] = None

    @classmethod
    def instance(cls) -> SavedCities:
        if cls._instance is None:
            cls._instance = cls()
        return cls._instance

    def __init__(self) -> None:
        super().__init__()
        self.names: list[str] = []
        # The one the clocks show, empty for local time
        self.shown = ""
        path = app_data_path(CITIES_FILE)
        if not path.exists():
            return
        try:
            data = json.loads(path.read_text(encoding="utf-8"))
            self.names = [name for name in data["cities"] if name in CITIES]
            self.shown = data["shown"]
        except (OSError, ValueError, KeyError, TypeError) as e:
            logging.warning("Could not read %s: %s", path, e)

    def add(self, name: str) -> None:
        if name in CITIES and name not in self.names:
            self.names.append(name)
            self._save()

    def remove(self, name: str) -> None:
        self.names = [other for other in self.names if other != name]
        if self.shown == name:
            self.shown = ""
        self._save()

    def show(self, name: str) -> None:
        self.shown = name if name in self.names else ""
        self._save()

    def _save(self) -> None:
        data = {"cities": self.names, "shown": self.shown}
        path = app_data_path(CITIES_FILE)
        try:
            path.write_text(json.dumps(data, indent=2, ensure_ascii=False), encoding="utf-8")
        except OSError as e:
            logging.error("Could not write %s: %s", path, e)
        self.changed.emit()
