from collections.abc import Callable, Iterator
from datetime import datetime, timedelta
from types import SimpleNamespace
from typing import Any

import pytest
from PyQt6 import sip
from PyQt6.QtCore import Q_ARG, QByteArray, QDateTime, QLocale, QMetaObject, QObject, QPointF, QTimeZone, QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem, QQuickWindow

from core.qml_types import register_qml_types
from core.services.clock import alarms
from core.services.clock.alarms import ALARMS_FILE, Alarm, AlarmClock, AlarmService
from core.services.clock.cities import CITIES_FILE, SavedCities
from core.services.clock.time_zones import TimeZones
from core.utils.notifier import DEFAULT_SOUND
from core.utils.system import app_data_path
from core.widget_files import BUILTIN_WIDGETS_DIR
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import wait

type MakeClock = Callable[..., QQuickItem]

NOW = datetime(2026, 12, 16, 7, 30, 5)
EVERY_DAY = list(range(7))
DAY = "yyyy-MM-dd HH t"


class Sounds(list[str | None]):
    def play(self, path: str | None, _flags: int) -> None:
        self.append(path)


def _restart() -> None:
    # The garbage collector crashes Python when it finds a clock that was not deleted
    for clock in AlarmService.instance().widgets[:]:
        sip.delete(clock)
    AlarmService._instance = None  # pyright: ignore[reportPrivateUsage]
    SavedCities._instance = None  # pyright: ignore[reportPrivateUsage]


@pytest.fixture(autouse=True)
def sounds(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch) -> Iterator[list[str | None]]:
    sounds = Sounds()
    monkeypatch.setattr("core.utils.notifier.winsound.PlaySound", sounds.play)
    for file in (ALARMS_FILE, CITIES_FILE):
        app_data_path(file).unlink(missing_ok=True)
    _restart()
    yield sounds
    _restart()


@pytest.fixture
def now(monkeypatch: pytest.MonkeyPatch) -> SimpleNamespace:
    clock = SimpleNamespace(value=NOW)
    monkeypatch.setattr(alarms, "time", SimpleNamespace(time=lambda: clock.value.timestamp()))
    return clock


@pytest.fixture
def make_clock(qapp: QGuiApplication) -> Iterator[MakeClock]:
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    windows: list[QQuickWindow] = []

    def make(edge: str = "top", **settings: Any) -> QQuickItem:
        component = QQmlComponent(engine, QUrl.fromLocalFile(str(BUILTIN_WIDGETS_DIR / "Clock" / "Clock.qml")))
        clock = create_with_bar(component, edge=edge)
        assert isinstance(clock, QQuickItem), [error.toString() for error in component.errors()]
        for name, value in settings.items():
            clock.property("settings").setProperty(name, value)
        window = QQuickWindow()
        window.resize(400, 32)
        clock.setParent(window)
        clock.setParentItem(window.contentItem())
        window.show()
        windows.append(window)
        wait(50)
        return clock

    yield make
    for window in windows:
        sip.delete(window)


def _child(clock: QQuickItem, name: str) -> Any:
    child = clock.findChild(QObject, name)
    assert child is not None
    return child


def _call(target: QObject, name: str, *args: Any) -> None:
    QMetaObject.invokeMethod(target, name, *args)


def _time(zone: str = "") -> str:
    now = QDateTime.currentDateTime()
    return QLocale().toString(now.toTimeZone(QTimeZone(QByteArray(zone.encode()))) if zone else now, DAY)


def test_the_clock_shows_its_formats(make_clock: MakeClock):
    clock = make_clock(format="yyyy MMMM", alternateFormat="'alt'", locale="de_DE")
    assert clock.property("text") == QLocale("de_DE").toString(QDateTime.currentDateTime(), "yyyy MMMM")
    _call(clock, "toggleFormat")
    assert clock.property("text") == "alt"


def test_an_unknown_time_zone_shows_local_time(caplog: pytest.LogCaptureFixture):
    assert TimeZones().format("Mars/Olympus", DAY, "") == _time()
    assert "Unknown time zone 'Mars/Olympus'" in caplog.text


def test_middle_click_goes_through_the_time_zones(make_clock: MakeClock):
    clock = make_clock(format=DAY, timeZones=["UTC", "Asia/Kolkata"])
    for zone in ("UTC", "Asia/Kolkata", "UTC"):
        assert clock.property("text") == _time(zone)
        _call(clock, "nextTimeZone")


def test_every_clock_shows_the_chosen_city(make_clock: MakeClock):
    clocks = [make_clock(format=DAY), make_clock(format=DAY)]
    TimeZones().addCity("Tokyo")
    _call(clocks[0], "showCity", Q_ARG(str, "Tokyo"))
    assert [clock.property("text") for clock in clocks] == [_time("Asia/Tokyo")] * 2
    TimeZones().removeCity("Tokyo")
    assert [clock.property("text") for clock in clocks] == [_time()] * 2


def test_cities_are_saved():
    zones = TimeZones()
    for name in ("Tokyo", "São Paulo", "Tokyo", "Atlantis"):
        zones.addCity(name)
    zones.showCity("São Paulo")
    _restart()
    zones = TimeZones()
    assert [city["name"] for city in zones.property("cities")] == ["Tokyo", "São Paulo"]
    assert zones.property("shownCity") == "São Paulo"


@pytest.mark.parametrize(
    ("text", "found"), [("san", ["San Francisco", "San Juan", "Santiago", "Busan"]), ("Zürich", ["Zurich", "Geneva"])]
)
def test_a_city_is_found_by_its_name(text: str, found: list[str]):
    assert [city["name"] for city in TimeZones().findCities(text)] == found


def test_the_calendar_opens_on_today_in_the_clock_zone(make_clock: MakeClock):
    clock = make_clock(timeZones=["Pacific/Kiritimati"])
    _call(clock, "toggleCalendar")
    calendar = _child(clock, "calendar")
    today = QDateTime.currentDateTime().toTimeZone(QTimeZone(QByteArray(b"Pacific/Kiritimati"))).date()
    assert calendar.property("visible")
    assert (calendar.property("year"), calendar.property("month")) == (today.year(), today.month() - 1)


def test_the_calendar_steps_across_the_new_year(make_clock: MakeClock):
    calendar = _child(make_clock(), "calendar")
    calendar.setProperty("year", 2026)
    calendar.setProperty("month", 11)
    _call(calendar, "showMonth", Q_ARG(int, 1))
    assert (calendar.property("year"), calendar.property("month")) == (2027, 0)


@pytest.mark.parametrize("edge", ["top", "bottom", "left", "right"])
def test_the_popup_opens_away_from_the_bar(make_clock: MakeClock, edge: str):
    clock = make_clock(edge=edge)
    window, screen = clock.window(), QGuiApplication.primaryScreen()
    assert window is not None and screen is not None
    area = screen.availableGeometry()
    window.setPosition(
        {"left": 0, "right": area.right() - 400}.get(edge, 200), {"top": 0, "bottom": area.bottom() - 32}.get(edge, 200)
    )
    _call(clock, "toggleCalendar")
    wait(50)
    popup = _child(clock, "calendar")
    corner = clock.mapToGlobal(QPointF(0, 0))
    assert {
        "top": popup.property("y") >= corner.y() + clock.height(),
        "bottom": popup.property("y") + popup.property("height") <= corner.y(),
        "left": popup.property("x") >= corner.x() + clock.width(),
        "right": popup.property("x") + popup.property("width") <= corner.x(),
    }[edge]


def _alarm(hour: int, minute: int, days: list[int], since: timedelta) -> Alarm:
    return Alarm(1, hour, minute, days, "Gym", True, (NOW - since).timestamp())


@pytest.mark.parametrize(
    ("alarm", "rings", "stays_on"),
    [
        (_alarm(7, 30, [], timedelta(hours=8)), True, False),
        (_alarm(7, 30, EVERY_DAY, timedelta(days=3)), True, True),
        (_alarm(7, 30, [3], timedelta(hours=8)), False, True),
        (_alarm(7, 31, [], timedelta(hours=8)), False, True),
        (_alarm(7, 30, [], timedelta(0)), False, True),
        (_alarm(7, 25, [], timedelta(hours=8)), False, False),
        (_alarm(7, 25, EVERY_DAY, timedelta(hours=8)), False, True),
    ],
    ids=["once", "daily after days asleep", "other weekday", "not yet", "set this minute", "late once", "late daily"],
)
def test_an_alarm_rings_only_at_its_time(now: SimpleNamespace, alarm: Alarm, rings: bool, stays_on: bool):
    clock = AlarmClock()
    AlarmService.instance().alarms = [alarm]
    AlarmService.instance().check()
    assert bool(clock.property("ringing")) == rings
    assert alarm.on == stays_on


def _ring_alarm() -> AlarmClock:
    clock = AlarmClock()
    AlarmService.instance().alarms = [_alarm(7, 30, EVERY_DAY, timedelta(hours=8))]
    AlarmService.instance().check()
    assert clock.property("ringing")["name"] == "Gym"
    return clock


def test_a_snoozed_alarm_rings_again(now: SimpleNamespace):
    clock = _ring_alarm()
    clock.snooze(5)
    assert clock.property("ringing") is None
    now.value += timedelta(minutes=5)
    AlarmService.instance().check()
    assert clock.property("ringing")["name"] == "Gym"


@pytest.mark.parametrize("end", ["turnAlarm", "removeAlarm"])
def test_turning_off_or_deleting_an_alarm_stops_it(now: SimpleNamespace, sounds: list[str | None], end: str):
    clock = _ring_alarm()
    getattr(clock, end)(*{"turnAlarm": (1, False), "removeAlarm": (1,)}[end])
    assert clock.property("ringing") is None
    assert sounds == [DEFAULT_SOUND, None]


def test_a_paused_timer_keeps_its_time_and_rings_at_its_end(now: SimpleNamespace):
    clock = AlarmClock()
    clock.runTimer(300, "Tea")
    now.value += timedelta(seconds=100)
    clock.pauseTimer(1)
    now.value += timedelta(hours=1)
    clock.resumeTimer(1)
    now.value += timedelta(seconds=199)
    AlarmService.instance().check()
    assert clock.property("ringing") is None
    now.value += timedelta(seconds=1)
    AlarmService.instance().check()
    assert (clock.property("ringing")["name"], clock.property("timers")) == ("Tea", [])


def test_the_sound_repeats_until_it_is_stopped(now: SimpleNamespace, sounds: list[str | None]):
    clock = AlarmClock()
    clock.soundInterval = 500
    clock.runTimer(60, "Egg")
    now.value += timedelta(seconds=60)
    AlarmService.instance().check()
    wait(700)
    clock.stop()
    wait(600)
    assert sounds == [DEFAULT_SOUND, DEFAULT_SOUND, None]


def test_alarms_timers_and_what_rings_are_saved(now: SimpleNamespace):
    clock = _ring_alarm()
    clock.saveAlarm(0, 22, 0, [4, 0], "Backup")
    clock.runTimer(60, "Egg")
    saved = clock.property("alarms"), clock.property("timers"), clock.property("ringing")
    _restart()
    clock = AlarmClock()
    AlarmService.instance().check()
    assert (clock.property("alarms"), clock.property("timers"), clock.property("ringing")) == saved


@pytest.mark.parametrize(("file", "name"), [(ALARMS_FILE, "alarms"), (CITIES_FILE, "cities")])
def test_a_broken_file_is_logged(caplog: pytest.LogCaptureFixture, file: str, name: str):
    app_data_path(file).write_text("[", encoding="utf-8")
    _restart()
    assert (AlarmClock() if name == "alarms" else TimeZones()).property(name) == []
    assert "Could not read" in caplog.text


def test_one_clock_shows_what_rings_until_it_is_stopped(make_clock: MakeClock, now: SimpleNamespace):
    windows = [_child(make_clock(), "ringing"), _child(make_clock(), "ringing")]
    AlarmService.instance().run_timer(60, "Tea")
    now.value += timedelta(seconds=60)
    AlarmService.instance().check()
    assert [window.isVisible() for window in windows] == [True, False]
    assert windows[0].findChild(QObject, "ringTitle").property("text") == "Tea"
    AlarmService.instance().stop()
    wait(300)
    assert not windows[0].isVisible()
