import json
import logging
import time
from collections.abc import Callable, Iterator
from datetime import datetime, timedelta
from pathlib import Path
from types import SimpleNamespace
from typing import Any

import pytest
from PyQt6.QtCore import (
    Q_ARG,
    Q_RETURN_ARG,
    QByteArray,
    QDate,
    QDateTime,
    QEventLoop,
    QLocale,
    QMetaObject,
    QObject,
    QPoint,
    QPointF,
    Qt,
    QTimer,
    QTimeZone,
    QUrl,
)
from PyQt6.QtGui import QColor, QGuiApplication, QWheelEvent
from PyQt6.QtQml import QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem, QQuickWindow

from core import widget_files
from core.qml_types import register_qml_types
from core.services.clock import alarms
from core.services.clock.alarms import Alarm, AlarmClock, AlarmService, Ring
from core.services.clock.time_zones import TimeZones
from core.utils.notifier import DEFAULT_SOUND
from core.utils.system import app_data_path
from core.widget_files import BUILTIN_WIDGETS_DIR, find_widget_file
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.widgets import write_widget

CLOCK = BUILTIN_WIDGETS_DIR / "Clock" / "Clock.qml"

type MakeClock = Callable[..., QQuickItem]

NOW = datetime(2026, 12, 16, 7, 30, 5)
EVERY_DAY = list(range(7))


class Sounds:
    def __init__(self) -> None:
        self.played: list[str | None] = []

    def play(self, path: str | None, _flags: int) -> None:
        self.played.append(path)


@pytest.fixture(autouse=True)
def sounds(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch) -> list[str | None]:
    sounds = Sounds()
    monkeypatch.setattr("core.utils.notifier.winsound.PlaySound", sounds.play)
    monkeypatch.setattr(AlarmService, "_instance", None)
    app_data_path(alarms.ALARMS_FILE).unlink(missing_ok=True)
    return sounds.played


@pytest.fixture
def now(monkeypatch: pytest.MonkeyPatch) -> SimpleNamespace:
    clock = SimpleNamespace(value=NOW)
    monkeypatch.setattr(alarms, "time", SimpleNamespace(time=lambda: clock.value.timestamp()))
    return clock


@pytest.fixture
def engine(qapp: QGuiApplication) -> QQmlEngine:
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    return engine


@pytest.fixture
def make_clock(engine: QQmlEngine) -> Iterator[MakeClock]:
    windows: list[QQuickWindow] = []
    clocks: list[QQuickItem] = []

    def make(path: Path = CLOCK, window_y: int = 0, edge: str = "top", **settings: Any) -> QQuickItem:
        window = QQuickWindow()
        window.setGeometry(0, window_y, 400, 32)
        windows.append(window)
        component = QQmlComponent(engine, QUrl.fromLocalFile(str(path)))
        clock = create_with_bar(component, edge=edge)
        assert isinstance(clock, QQuickItem), [error.toString() for error in component.errors()]
        group = clock.property("settings")
        for name, value in settings.items():
            group.setProperty(name, value)
        clock.setParentItem(window.contentItem())
        clock.setHeight(32)
        window.show()
        _wait(50)
        clocks.append(clock)
        return clock

    yield make
    for window in windows:
        window.close()


def _wait(ms: int) -> None:
    loop = QEventLoop()
    QTimer.singleShot(ms, loop.quit)
    loop.exec()


def _zone_time(zone: str, pattern: str) -> str:
    return QLocale().toString(QDateTime.currentDateTime().toTimeZone(QTimeZone(QByteArray(zone.encode()))), pattern)


def _calendar(clock: QQuickItem) -> QObject:
    calendar = clock.findChild(QObject, "calendar")
    assert calendar is not None
    return calendar


def _call(target: QObject, name: str, *args: Any) -> None:
    QMetaObject.invokeMethod(target, name, *args)


def test_clock_is_the_builtin_widget_for_its_name():
    assert find_widget_file("clock") == CLOCK


def test_default_format_shows_hours_and_minutes(make_clock: MakeClock):
    before = QDateTime.currentDateTime().toString("HH:mm")
    text = make_clock().property("text")
    assert text in (before, QDateTime.currentDateTime().toString("HH:mm"))


def test_format_uses_the_given_locale(make_clock: MakeClock):
    clock = make_clock(format="yyyy MMMM", locale="de_DE")
    assert clock.property("text") == QLocale("de_DE").toString(QDateTime.currentDateTime(), "yyyy MMMM")


def test_right_click_format_replaces_the_format(make_clock: MakeClock):
    clock = make_clock(format="'main'", alternateFormat="'alt'")
    assert clock.property("text") == "main"
    _call(clock, "toggleFormat")
    assert clock.property("text") == "alt"


@pytest.mark.parametrize(("format", "longest"), [("HH:mm:ss", 1000), ("HH:mm", 60000)])
def test_the_next_tick_lines_up_with_what_is_shown(make_clock: MakeClock, format: str, longest: int):
    clock = make_clock(format=format)
    wait = QMetaObject.invokeMethod(clock, "nextTick", Q_RETURN_ARG(int))
    assert 0 < wait <= longest


def test_a_user_file_overrides_the_clock_settings(
    make_clock: MakeClock, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
):
    user_file = write_widget(
        tmp_path, "clock", "import Yasb.Widgets\n\nClock {\n    settings.format: \"'custom'\"\n}\n"
    )
    monkeypatch.setattr(widget_files, "USER_WIDGETS_DIR", tmp_path)

    path = find_widget_file("clock")
    assert path is not None
    assert path == user_file
    assert make_clock(path).property("text") == "custom"


@pytest.mark.parametrize("zone", ["UTC", "Asia/Kolkata", "America/New_York"])
def test_time_zones_format_in_the_given_zone(zone: str):
    assert TimeZones().format(zone, "t", "") == _zone_time(zone, "t")


@pytest.mark.parametrize("zone", ["", "local"])
def test_time_zones_use_local_time_without_a_zone(zone: str):
    assert TimeZones().format(zone, "t", "") == QLocale().toString(QDateTime.currentDateTime(), "t")


def test_an_unknown_time_zone_falls_back_to_local_and_warns_once(caplog: pytest.LogCaptureFixture):
    zones = TimeZones()
    with caplog.at_level(logging.WARNING):
        for _ in range(2):
            assert zones.format("Mars/Olympus", "t", "") == QLocale().toString(QDateTime.currentDateTime(), "t")
    assert [record.getMessage() for record in caplog.records].count(
        "Unknown time zone 'Mars/Olympus', showing local time instead"
    ) == 1


def test_middle_click_cycles_through_the_time_zones(make_clock: MakeClock):
    clock = make_clock(format="t", timeZones=["UTC", "Asia/Kolkata"])
    assert clock.property("text") == _zone_time("UTC", "t")
    _call(clock, "nextTimeZone")
    assert clock.property("text") == _zone_time("Asia/Kolkata", "t")
    _call(clock, "nextTimeZone")
    assert clock.property("text") == _zone_time("UTC", "t")


@pytest.mark.parametrize("zone", ["Pacific/Kiritimati", "Pacific/Pago_Pago"])
def test_the_calendar_opens_on_today_in_the_clock_zone(make_clock: MakeClock, zone: str):
    clock = make_clock(timeZones=[zone])
    _call(clock, "toggleCalendar")
    calendar = _calendar(clock)
    assert calendar.property("visible")

    today = QDateTime.currentDateTime().toTimeZone(QTimeZone(QByteArray(zone.encode()))).date()
    shown = calendar.property("today").date()
    assert QDate(shown.year(), shown.month(), shown.day()) == today
    assert (calendar.property("month"), calendar.property("year")) == (today.month() - 1, today.year())

    # It fades out before it hides
    _call(clock, "toggleCalendar")
    for _ in range(100):
        if not calendar.property("visible"):
            break
        _wait(10)
    assert not calendar.property("visible")


def test_the_calendar_steps_across_the_new_year(make_clock: MakeClock):
    calendar = _calendar(make_clock(locale="de_DE"))
    calendar.setProperty("year", 2026)
    calendar.setProperty("month", 11)
    title = calendar.findChild(QObject, "title")
    assert title is not None
    assert title.property("text") == f"{QLocale('de_DE').standaloneMonthName(12)} 2026"

    _call(calendar, "showMonth", Q_ARG(int, 1))
    assert (calendar.property("month"), calendar.property("year")) == (0, 2027)


@pytest.mark.parametrize("edge", ["top", "bottom", "left", "right"])
def test_the_calendar_opens_away_from_the_bar_edge(make_clock: MakeClock, edge: str):
    clock = make_clock(edge=edge)
    window = clock.window()
    assert window is not None
    on = window.screen()
    assert on is not None
    # Against the screen edge its bar is on, like a bar, so the calendar has room on the other side
    screen = on.availableGeometry()
    window.setPosition(
        {"left": screen.left() + 16, "right": screen.right() - window.width() - 16}.get(
            edge, screen.center().x() - window.width() // 2
        ),
        {"top": screen.top() + 16, "bottom": screen.bottom() - window.height() - 16}.get(edge, screen.center().y()),
    )
    _call(clock, "toggleCalendar")
    _wait(50)
    calendar = _calendar(clock)
    # The calendar has a window of its own, placed on the screen
    origin = clock.mapToGlobal(QPointF(0, 0))
    x, y = calendar.property("x"), calendar.property("y")
    width, height = calendar.property("width"), calendar.property("height")
    away = {
        "top": y >= origin.y() + clock.height(),
        "bottom": y + height <= origin.y(),
        "left": x >= origin.x() + clock.width(),
        "right": x + width <= origin.x(),
    }
    assert away[edge]


def test_the_clock_takes_the_text_colour_of_its_theme(make_clock: MakeClock):
    clock = make_clock()
    text = clock.property("bar").property("theme").property("colors").property("text")
    assert clock.property("color").rgba() == text.rgba()


def test_a_colour_in_the_clock_file_beats_the_theme(make_clock: MakeClock, tmp_path: Path):
    (tmp_path / "clock.qml").write_text('import Yasb.Widgets\n\nClock {\n    color: "#ff0000"\n}\n')
    clock = make_clock(tmp_path / "clock.qml")
    assert clock.property("color") == QColor("#ff0000")


def _alarm(hour: int, minute: int, days: list[int], since: timedelta) -> Alarm:
    return Alarm(1, hour, minute, days, "Gym", True, (NOW - since).timestamp())


@pytest.mark.parametrize(
    ("alarm", "rings", "stays_on"),
    [
        (_alarm(7, 30, [], timedelta(hours=8)), True, False),
        (_alarm(7, 30, EVERY_DAY, timedelta(hours=8)), True, True),
        (_alarm(7, 30, EVERY_DAY, timedelta(days=3)), True, True),
        (_alarm(7, 30, [3], timedelta(hours=8)), False, True),
        (_alarm(7, 31, [], timedelta(hours=8)), False, True),
        (_alarm(7, 25, [], timedelta(hours=8)), False, False),
        (_alarm(7, 25, EVERY_DAY, timedelta(days=3)), False, True),
    ],
    ids=["once", "daily", "daily after days asleep", "other weekday", "not yet", "late once", "late daily"],
)
def test_an_alarm_rings_only_at_its_time(now: SimpleNamespace, alarm: Alarm, rings: bool, stays_on: bool):
    clock = AlarmClock()
    service = AlarmService.instance()
    service.alarms = [alarm]
    service.check()
    assert bool(clock.property("ringing")) == rings
    assert alarm.on == stays_on
    service.check()
    assert len(service.ringing) == rings


def test_an_unanswered_alarm_waits_only_once(now: SimpleNamespace):
    clock = AlarmClock()
    service = AlarmService.instance()
    service.alarms = [_alarm(7, 30, EVERY_DAY, timedelta(hours=8))]
    service.ringing = [Ring(1, "timer", "Tea", NOW.timestamp(), 60)]
    for _ in range(3):
        service.check()
        now.value += timedelta(days=1)
    assert [ring.kind for ring in service.ringing] == ["timer", "alarm"]
    clock.stop()
    assert datetime.fromtimestamp(clock.property("ringing")["at"] / 1000) == datetime(2026, 12, 18, 7, 30)


def test_an_alarm_set_for_this_minute_rings_tomorrow(now: SimpleNamespace):
    clock = AlarmClock()
    clock.saveAlarm(0, 7, 30, [], "")
    AlarmService.instance().check()
    assert clock.property("ringing") is None
    now.value += timedelta(days=1)
    AlarmService.instance().check()
    assert clock.property("ringing") is not None


@pytest.mark.parametrize(("late", "rings"), [(10, True), (120, False)])
def test_a_timer_rings_unless_it_ended_long_ago(now: SimpleNamespace, late: int, rings: bool):
    clock = AlarmClock()
    clock.runTimer(300, "Tea")
    now.value += timedelta(seconds=300 + late)
    AlarmService.instance().check()
    assert clock.property("timers") == []
    ringing = clock.property("ringing")
    assert bool(ringing) == rings
    if rings:
        assert (ringing["kind"], ringing["name"], ringing["duration"]) == ("timer", "Tea", 300)


def test_the_next_timer_comes_first_and_paused_ones_last(now: SimpleNamespace):
    clock = AlarmClock()
    for seconds, name in ((60, "Egg"), (1800, "Laundry"), (300, "Tea")):
        clock.runTimer(seconds, name)
    clock.pauseTimer(1)
    assert [(timer["name"], timer["paused"]) for timer in clock.property("timers")] == [
        ("Tea", 0),
        ("Laundry", 0),
        ("Egg", 60),
    ]
    clock.cancelTimer(3)
    assert [timer["name"] for timer in clock.property("timers")] == ["Laundry", "Egg"]


def test_a_paused_timer_keeps_its_time(now: SimpleNamespace):
    clock = AlarmClock()
    clock.runTimer(300, "")
    now.value += timedelta(seconds=100)
    clock.pauseTimer(1)
    now.value += timedelta(hours=1)
    clock.resumeTimer(1)
    (timer,) = clock.property("timers")
    assert (timer["paused"], timer["endsAt"]) == (0, (now.value.timestamp() + 200) * 1000)


def test_a_snoozed_timer_is_a_new_timer(now: SimpleNamespace):
    clock = AlarmClock()
    clock.runTimer(60, "Egg")
    now.value += timedelta(seconds=60)
    AlarmService.instance().check()
    clock.snooze(5)
    assert clock.property("ringing") is None
    assert [(timer["name"], timer["duration"]) for timer in clock.property("timers")] == [("Egg", 300)]


def _snoozed(days: list[int]) -> AlarmClock:
    clock = AlarmClock()
    service = AlarmService.instance()
    service.alarms = [_alarm(7, 30, days, timedelta(hours=8))]
    service.check()
    clock.snooze(5)
    return clock


@pytest.mark.parametrize("days", [[], EVERY_DAY], ids=["once", "daily"])
def test_a_snoozed_alarm_rings_again(now: SimpleNamespace, days: list[int]):
    clock = _snoozed(days)
    assert clock.property("ringing") is None
    now.value += timedelta(minutes=5)
    (alarm,) = clock.property("alarms")
    assert (alarm["id"], alarm["on"], alarm["snoozedUntil"]) == (1, True, now.value.timestamp() * 1000)

    AlarmService.instance().check()
    ringing = clock.property("ringing")
    assert datetime.fromtimestamp(ringing["at"] / 1000) == datetime(2026, 12, 16, 7, 30)
    clock.stop()
    (alarm,) = clock.property("alarms")
    assert (alarm["on"], alarm["snoozedUntil"]) == (bool(days), 0)


def test_a_snooze_that_ended_long_ago_is_skipped(now: SimpleNamespace):
    clock = _snoozed([])
    now.value += timedelta(minutes=10)
    AlarmService.instance().check()
    assert clock.property("ringing") is None
    assert [alarm["on"] for alarm in clock.property("alarms")] == [False]


@pytest.mark.parametrize("end", ["turnAlarm", "removeAlarm", "saveAlarm"])
def test_turning_off_deleting_or_changing_an_alarm_ends_its_snooze(now: SimpleNamespace, end: str):
    clock = _snoozed(EVERY_DAY)
    arguments = {"turnAlarm": (1, False), "removeAlarm": (1,), "saveAlarm": (1, 9, 0, EVERY_DAY, "Gym")}[end]
    getattr(clock, end)(*arguments)
    now.value += timedelta(minutes=5)
    AlarmService.instance().check()
    assert clock.property("ringing") is None


def test_the_sound_repeats_until_it_is_stopped(now: SimpleNamespace, sounds: list[str | None]):
    clock = AlarmClock()
    clock.soundInterval = 500
    service = AlarmService.instance()
    service.check()
    service.ringing = [Ring(1, "alarm", "Gym", NOW.timestamp())]
    service._start_sound()  # pyright: ignore[reportPrivateUsage]
    _wait(700)
    assert len(sounds) == 2
    clock.stop()
    assert sounds[-1] is None
    _wait(700)
    assert len(sounds) == 3


def test_a_missing_sound_file_plays_yasbs_sound(
    now: SimpleNamespace, sounds: list[str | None], caplog: pytest.LogCaptureFixture
):
    clock = AlarmClock()
    clock.soundFile = "C:/missing.wav"
    clock.soundInterval = 500
    clock.runTimer(60, "Egg")
    now.value += timedelta(seconds=60)
    AlarmService.instance().check()
    _wait(700)
    clock.stop()
    assert sounds == [DEFAULT_SOUND, DEFAULT_SOUND, None]
    assert caplog.text.count("missing.wav") == 1


def test_the_sound_ends_by_itself_and_the_alarm_stays(now: SimpleNamespace, sounds: list[str | None]):
    clock = AlarmClock()
    clock.soundInterval = 500
    service = AlarmService.instance()
    service.ringing = [Ring(1, "alarm", "Gym", NOW.timestamp())]
    service._start_sound()  # pyright: ignore[reportPrivateUsage]
    now.value += timedelta(seconds=61)
    _wait(700)
    assert len(sounds) == 1
    assert clock.property("ringing") is not None
    clock.stop()
    assert sounds[-1] is None


@pytest.mark.parametrize("end", ["turnAlarm", "removeAlarm"])
def test_turning_off_or_deleting_an_alarm_stops_it(now: SimpleNamespace, sounds: list[str | None], end: str):
    clock, second = AlarmClock(), AlarmClock()
    service = AlarmService.instance()
    service.alarms = [_alarm(7, 30, EVERY_DAY, timedelta(hours=8))]
    service.check()
    service.ringing.append(Ring(1, "timer", "Tea", NOW.timestamp(), 60))
    arguments = {"turnAlarm": (1, False), "removeAlarm": (1,)}[end]
    getattr(second, end)(*arguments)
    assert None in sounds
    assert clock.property("ringing")["kind"] == "timer"


def test_deleting_an_alarm_that_waits_leaves_the_first_ringing(now: SimpleNamespace, sounds: list[str | None]):
    clock = AlarmClock()
    service = AlarmService.instance()
    service.alarms = [_alarm(7, 30, EVERY_DAY, timedelta(hours=8))]
    service.ringing = [Ring(1, "timer", "Tea", NOW.timestamp(), 60)]
    service.check()
    clock.removeAlarm(1)
    assert [ring.kind for ring in service.ringing] == ["timer"]
    assert None not in sounds


def test_alarms_are_saved(now: SimpleNamespace, monkeypatch: pytest.MonkeyPatch):
    clock = AlarmClock()
    clock.saveAlarm(0, 22, 0, [], "Backup")
    clock.saveAlarm(0, 7, 30, [4, 0], "Gym")
    clock.turnAlarm(1, False)
    clock.runTimer(60, "Egg")
    monkeypatch.setattr(AlarmService, "_instance", None)
    clock = AlarmClock()
    assert clock.property("alarms") == [
        {"id": 2, "hour": 7, "minute": 30, "days": [0, 4], "name": "Gym", "on": True, "snoozedUntil": 0},
        {"id": 1, "hour": 22, "minute": 0, "days": [], "name": "Backup", "on": False, "snoozedUntil": 0},
    ]
    assert [timer["name"] for timer in clock.property("timers")] == ["Egg"]
    clock.removeAlarm(2)
    clock.saveAlarm(1, 23, 0, [], "Backup")
    assert [(alarm["hour"], alarm["on"]) for alarm in clock.property("alarms")] == [(23, True)]


@pytest.mark.parametrize(("passed", "plays"), [(20, True), (90, False)])
def test_an_unanswered_alarm_comes_back_after_a_restart(
    now: SimpleNamespace, monkeypatch: pytest.MonkeyPatch, sounds: list[str | None], passed: int, plays: bool
):
    AlarmClock()
    AlarmService.instance().alarms = [_alarm(7, 30, [], timedelta(hours=8))]
    AlarmService.instance().check()
    sounds.clear()
    now.value += timedelta(seconds=passed)
    monkeypatch.setattr(AlarmService, "_instance", None)
    clock = AlarmClock()
    assert clock.property("ringing") is None
    AlarmService.instance().check()
    assert clock.property("ringing")["name"] == "Gym"
    assert bool(sounds) == plays
    clock.stop()
    monkeypatch.setattr(AlarmService, "_instance", None)
    clock = AlarmClock()
    AlarmService.instance().check()
    assert clock.property("ringing") is None


def test_an_alarm_rings_on_when_the_bars_are_made_again(make_clock: MakeClock, sounds: list[str | None]):
    clock = make_clock()
    service = AlarmService.instance()
    service.alarms = [Alarm(1, 0, 0, [], "Gym", True, 0, time.time())]
    service.check()
    clock.deleteLater()
    _wait(50)
    assert sounds[-1] is None
    clock = make_clock(window_y=600, edge="bottom")
    window = clock.findChild(QQuickWindow, "ringing")
    assert window is not None and window.isVisible()
    assert window.y() + window.height() == 600 - clock.property("settings").property("popupGap")
    assert sounds[-1] is not None


def test_a_broken_alarms_file_is_logged(caplog: pytest.LogCaptureFixture):
    app_data_path(alarms.ALARMS_FILE).write_text(json.dumps({"alarms": [{"id": 1}]}), encoding="utf-8")
    assert AlarmClock().property("alarms") == []
    assert "Could not read" in caplog.text


def test_only_the_first_clock_shows_what_rings(make_clock: MakeClock):
    first, second = make_clock(), make_clock()
    service = AlarmService.instance()
    service.ringing = [Ring(1, "alarm", "Gym", NOW.timestamp())]
    service.ringing_changed.emit()
    assert (first.property("rings"), second.property("rings")) == (True, False)
    first.deleteLater()
    _wait(50)
    assert second.property("rings")


def test_the_ringing_window_names_the_alarm(make_clock: MakeClock):
    clock = make_clock()
    window = clock.findChild(QQuickWindow, "ringing")
    assert window is not None and not window.isVisible()
    service = AlarmService.instance()
    service.ringing = [Ring(1, "alarm", "Gym", NOW.timestamp()), Ring(0, "timer", "", NOW.timestamp(), 3900)]
    service.ringing_changed.emit()
    shown = [window.findChild(QObject, name) for name in ("ringTitle", "ringText")]
    assert window.isVisible()
    assert [text.property("text") for text in shown if text] == ["Gym", "07:30"]
    service.stop()
    assert [text.property("text") for text in shown if text] == ["Time's up", "1 h 5 min"]
    service.stop()
    _wait(300)
    assert not window.isVisible()


def test_the_ringing_window_stays_off_a_bottom_bar(make_clock: MakeClock):
    clock = make_clock(window_y=600, edge="bottom")
    window = clock.findChild(QQuickWindow, "ringing")
    assert window is not None
    gap = clock.property("settings").property("popupGap")
    service = AlarmService.instance()
    service.ringing = [
        Ring(1, "timer", "Tea", NOW.timestamp(), 60),
        Ring(2, "alarm", "Long name " * 9, NOW.timestamp()),
    ]
    service.ringing_changed.emit()
    _wait(50)
    assert window.y() + window.height() == 600 - gap
    service.stop()
    _wait(50)
    assert window.y() + window.height() == 600 - gap


def test_ringing_closes_the_popup(make_clock: MakeClock):
    clock = make_clock()
    _call(clock, "toggleCalendar")
    calendar = _calendar(clock)
    calendar.setProperty("pinned", True)
    _wait(50)
    service = AlarmService.instance()
    service.ringing = [Ring(1, "alarm", "Gym", NOW.timestamp())]
    service.ringing_changed.emit()
    _wait(300)
    assert not calendar.property("visible")


def test_the_time_picker_adds_up_small_scrolls(make_clock: MakeClock):
    clock = make_clock()
    _call(clock, "toggleCalendar")
    _call(clock, "addAlarm")
    _wait(50)
    minutes = clock.findChild(QQuickItem, "minutes")
    assert minutes is not None
    window = minutes.window()
    assert window is not None
    at = minutes.mapToScene(QPointF(20, 60))
    for _ in range(12):
        wheel = QWheelEvent(
            at,
            window.mapToGlobal(at),
            QPoint(),
            QPoint(0, -10),
            Qt.MouseButton.NoButton,
            Qt.KeyboardModifier.NoModifier,
            Qt.ScrollPhase.NoScrollPhase,
            False,
        )
        QGuiApplication.sendEvent(window, wheel)
    assert minutes.property("value") == 1


def test_turning_an_alarm_off_keeps_the_list_where_it_is(make_clock: MakeClock):
    clock = make_clock()
    service = AlarmService.instance()
    for hour in range(8):
        service.save_alarm(0, hour, 0, [], "")
    _call(clock, "toggleCalendar")
    tabs, cards = clock.findChild(QObject, "tabs"), clock.findChild(QQuickItem, "alarms")
    assert tabs is not None and cards is not None
    tabs.setProperty("currentIndex", 1)
    _wait(50)
    cards.setProperty("contentY", 150)
    service.turn_alarm(7, False)
    _wait(50)
    assert cards.property("contentY") == 150


def test_a_running_timer_shows_beside_the_time(make_clock: MakeClock):
    clock = make_clock(format="'now'")
    width = clock.implicitWidth()
    AlarmService.instance().run_timer(300, "")
    assert clock.implicitWidth() > width
    AlarmService.instance().cancel_timer(1)
    assert clock.implicitWidth() == width


def test_without_alarms_the_popup_is_the_calendar(make_clock: MakeClock):
    height = _calendar(make_clock()).property("height")
    assert _calendar(make_clock(showAlarms=False)).property("height") < height
