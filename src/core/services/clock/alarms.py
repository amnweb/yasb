import json
import logging
import math
import time
from dataclasses import asdict, dataclass
from datetime import datetime, timedelta
from datetime import time as day_time
from typing import Any

from PyQt6.QtCore import QObject, Qt, QTimer, pyqtProperty, pyqtSignal, pyqtSlot

from core.utils.notifier import Notifier
from core.utils.qml import qml_property
from core.utils.system import app_data_path

ALARMS_FILE = "services/clock/alarms.json"
# Seconds, anything later than this is skipped
TOO_LATE = 60


# Times are Unix seconds here, milliseconds in QML
@dataclass
class Alarm:
    id: int
    hour: int
    minute: int
    # 0 is Monday, empty rings once
    days: list[int]
    name: str
    on: bool
    # Rings at the first match after this
    after: float
    # 0 when not snoozed
    snoozed_until: float = 0

    def next_ring(self, after: float) -> float:
        today = datetime.fromtimestamp(after).date()
        for days in range(8):
            at = datetime.combine(today + timedelta(days=days), day_time(self.hour, self.minute))
            if at.timestamp() > after and (not self.days or at.weekday() in self.days):
                return at.timestamp()
        return math.inf

    def last_time(self, now: float) -> float:
        at = datetime.fromtimestamp(now).replace(hour=self.hour, minute=self.minute, second=0, microsecond=0)
        return (at if at.timestamp() <= now else at - timedelta(days=1)).timestamp()


@dataclass
class Ring:
    id: int
    # "alarm" or "timer"
    kind: str
    name: str
    at: float
    # Seconds, timers only
    duration: int = 0
    sound_until: float = 0


@dataclass
class CountdownTimer:
    id: int
    name: str
    # Seconds
    duration: int
    # 0 while paused
    ends_at: float
    # Seconds left while paused
    paused: int = 0


class AlarmService(QObject):
    alarms_changed = pyqtSignal()
    timers_changed = pyqtSignal()
    now_changed = pyqtSignal()
    ringing_changed = pyqtSignal()

    _instance: AlarmService | None = None

    @classmethod
    def instance(cls) -> AlarmService:
        if cls._instance is None:
            cls._instance = cls()
        return cls._instance

    def __init__(self) -> None:
        super().__init__()
        self.widgets: list[AlarmClock] = []
        self.alarms: list[Alarm] = []
        self.ringing: list[Ring] = []
        self.timers: list[CountdownTimer] = []
        # True once the bars are in place
        self.ready = False
        self._load()

        self._notifier = Notifier(self)
        self._sound_file = ""
        self._sound = QTimer(self)
        self._sound.timeout.connect(self._play)
        self._ticker = QTimer(self)
        self._ticker.setSingleShot(True)
        self._ticker.setTimerType(Qt.TimerType.PreciseTimer)
        self._ticker.timeout.connect(self.check)

    def _load(self) -> None:
        path = app_data_path(ALARMS_FILE)
        if not path.exists():
            return
        try:
            data = json.loads(path.read_text(encoding="utf-8"))
            self.alarms = [Alarm(**alarm) for alarm in data["alarms"]]
            self.timers = [CountdownTimer(**timer) for timer in data["timers"]]
            self.ringing = [Ring(**ring) for ring in data["ringing"]]
        except (OSError, ValueError, KeyError, TypeError) as e:
            logging.warning("Could not read %s: %s", path, e)

    def _save(self) -> None:
        data = {
            "alarms": [asdict(alarm) for alarm in self.alarms],
            "timers": [asdict(timer) for timer in self.timers],
            "ringing": [asdict(ring) for ring in self.ringing],
        }
        path = app_data_path(ALARMS_FILE)
        try:
            path.write_text(json.dumps(data, indent=2, ensure_ascii=False), encoding="utf-8")
        except OSError as e:
            logging.error("Could not write %s: %s", path, e)

    def register_widget(self, widget: AlarmClock) -> None:
        self.widgets.append(widget)
        # The widget gets its settings first
        self._ticker.start(0)

    def unregister_widget(self, widget: AlarmClock) -> None:
        self.widgets.remove(widget)
        if self.widgets:
            # Another clock takes over the ringing window
            self.ringing_changed.emit()
        else:
            self.ready = False
            self._ticker.stop()
            if self.ringing:
                self._silence()

    def check(self) -> None:
        """Rings what is due and schedules the next check."""
        now = time.time()
        rings: list[Ring] = []
        changed = False
        for alarm in self.alarms:
            if not alarm.on or (alarm.snoozed_until or alarm.next_ring(alarm.after)) > now:
                continue
            # After days asleep, today's ring may still be on time
            latest = alarm.next_ring(max(alarm.after, now - TOO_LATE))
            if latest <= now or now - alarm.snoozed_until < TOO_LATE:
                rings.append(Ring(alarm.id, "alarm", alarm.name, alarm.last_time(now)))
            alarm.on = bool(alarm.days)
            alarm.after = now
            alarm.snoozed_until = 0
            changed = True

        ended = [timer for timer in self.timers if 0 < timer.ends_at <= now]
        if ended:
            self.timers = [timer for timer in self.timers if timer not in ended]
            changed = True
        for timer in ended:
            if now - timer.ends_at < TOO_LATE:
                rings.append(Ring(timer.id, "timer", timer.name, timer.ends_at, timer.duration))

        new_bars = not self.ready
        self.ready = True
        if rings:
            # Don't queue the same alarm twice
            again = {ring.id for ring in rings if ring.kind == "alarm"}
            self.ringing = [ring for ring in self.ringing if ring.kind == "timer" or ring.id not in again] + rings
            self._start_sound()
        elif new_bars and self.ringing and now < self.ringing[0].sound_until:
            self._repeat_sound()
        if changed:
            self._save()
            self.alarms_changed.emit()
            self.timers_changed.emit()
        self.now_changed.emit()
        if rings or new_bars:
            self.ringing_changed.emit()
        self._schedule()

    def _schedule(self) -> None:
        # Every second for timers, every minute for alarms
        self._ticker.stop()
        running = [timer.ends_at for timer in self.timers if timer.ends_at]
        if not self.widgets or not (running or any(alarm.on for alarm in self.alarms)):
            return
        now = time.time()
        waits = [60 - now % 60, *(alarm.snoozed_until - now for alarm in self.alarms if alarm.snoozed_until)]
        waits += [(ends_at - now) % 1 or 1 for ends_at in running]
        self._ticker.start(max(1, math.ceil(min(waits) * 1000)))

    def _changed(self) -> None:
        self._save()
        self.alarms_changed.emit()
        self.timers_changed.emit()
        self.now_changed.emit()
        self._schedule()

    def _new_id(self) -> int:
        return max([0, *(item.id for item in (*self.alarms, *self.timers))]) + 1

    def save_alarm(self, alarm_id: int, hour: int, minute: int, days: list[int], name: str) -> None:
        alarm = Alarm(alarm_id or self._new_id(), hour, minute, days, name, True, time.time())
        self.alarms = [other for other in self.alarms if other.id != alarm_id]
        self.alarms.append(alarm)
        self._changed()

    def remove_alarm(self, alarm_id: int) -> None:
        self.alarms = [alarm for alarm in self.alarms if alarm.id != alarm_id]
        self._stop_alarm(alarm_id)
        self._changed()

    def turn_alarm(self, alarm_id: int, on: bool) -> None:
        for alarm in self.alarms:
            if alarm.id == alarm_id:
                alarm.on = on
                alarm.after = time.time()
                alarm.snoozed_until = 0
        if not on:
            self._stop_alarm(alarm_id)
        self._changed()

    def run_timer(self, seconds: int, name: str) -> None:
        self.timers.append(CountdownTimer(self._new_id(), name, seconds, time.time() + seconds))
        self._changed()

    def pause_timer(self, timer_id: int) -> None:
        for timer in self.timers:
            if timer.id == timer_id and timer.ends_at:
                timer.paused = max(1, math.ceil(timer.ends_at - time.time()))
                timer.ends_at = 0
        self._changed()

    def resume_timer(self, timer_id: int) -> None:
        for timer in self.timers:
            if timer.id == timer_id and timer.paused:
                timer.ends_at = time.time() + timer.paused
                timer.paused = 0
        self._changed()

    def cancel_timer(self, timer_id: int) -> None:
        self.timers = [timer for timer in self.timers if timer.id != timer_id]
        self._changed()

    def stop(self) -> None:
        self.ringing = self.ringing[1:]
        self._silence()
        self.ringing_changed.emit()
        if self.ringing:
            self._start_sound()
        self._save()

    def _stop_alarm(self, alarm_id: int) -> None:
        for ring in self.ringing:
            if ring.kind == "alarm" and ring.id == alarm_id:
                if ring is self.ringing[0]:
                    self.stop()
                else:
                    self.ringing.remove(ring)
                return

    def snooze(self, minutes: int) -> None:
        if not self.ringing:
            return
        ring = self.ringing[0]
        if ring.kind == "timer":
            self.run_timer(minutes * 60, ring.name)
        else:
            for alarm in self.alarms:
                if alarm.id == ring.id:
                    alarm.on = True
                    alarm.snoozed_until = time.time() + minutes * 60
            self._changed()
        self.stop()

    def _start_sound(self) -> None:
        self.ringing[0].sound_until = time.time() + self.widgets[0].sound_seconds
        self._repeat_sound()

    def _repeat_sound(self) -> None:
        self._sound_file = self.widgets[0].sound_file
        self._sound.start(self.widgets[0].sound_interval)
        self._play()

    def _play(self) -> None:
        if time.time() < self.ringing[0].sound_until:
            if not self._notifier.playSound(self._sound_file):
                self._sound_file = ""
                self._notifier.playSound()
        else:
            self._sound.stop()

    def _silence(self) -> None:
        self._sound.stop()
        self._notifier.stopSound()


def _alarm_row(alarm: Alarm) -> dict[str, Any]:
    row = asdict(alarm)
    del row["after"]
    row["snoozedUntil"] = row.pop("snoozed_until") * 1000
    return row


def _ring_row(ring: Ring) -> dict[str, Any]:
    row = asdict(ring)
    del row["sound_until"]
    row["at"] = ring.at * 1000
    return row


def _timer_row(timer: CountdownTimer) -> dict[str, Any]:
    row = asdict(timer)
    row["endsAt"] = row.pop("ends_at") * 1000
    return row


class AlarmClock(QObject):
    """Alarms and timers, shared by every AlarmClock."""

    alarmsChanged = pyqtSignal()
    timersChanged = pyqtSignal()
    nowChanged = pyqtSignal()
    ringingChanged = pyqtSignal()
    settingsChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None):
        super().__init__(parent)
        self.sound_file = ""
        self.sound_seconds = 60
        self.sound_interval = 3000
        self._service = service = AlarmService.instance()
        service.alarms_changed.connect(self.alarmsChanged)
        service.timers_changed.connect(self.timersChanged)
        service.now_changed.connect(self.nowChanged)
        service.ringing_changed.connect(self.ringingChanged)
        service.register_widget(self)
        self.destroyed.connect(lambda *_: service.unregister_widget(self))

    # [{id, hour, minute, days, name, on, snoozedUntil}], by time of day
    @qml_property("QVariantList", notify=alarmsChanged)
    def alarms(self) -> list[dict[str, Any]]:
        return [
            _alarm_row(alarm) for alarm in sorted(self._service.alarms, key=lambda alarm: (alarm.hour, alarm.minute))
        ]

    # {id, kind, name, at, duration}, only on the first AlarmClock
    @qml_property("QVariant", notify=ringingChanged)
    def ringing(self) -> dict[str, Any] | None:
        service = self._service
        shown = service.ready and service.ringing and service.widgets[0] is self
        return _ring_row(service.ringing[0]) if shown else None

    # [{id, name, duration, endsAt, paused}], next to ring first, paused last
    @qml_property("QVariantList", notify=timersChanged)
    def timers(self) -> list[dict[str, Any]]:
        return [
            _timer_row(timer) for timer in sorted(self._service.timers, key=lambda timer: timer.ends_at or math.inf)
        ]

    @qml_property(float, notify=nowChanged)
    def now(self) -> float:
        return time.time() * 1000

    def _get_sound_file(self) -> str:
        return self.sound_file

    def _set_sound_file(self, value: str) -> None:
        self.sound_file = value
        self.settingsChanged.emit()

    soundFile = pyqtProperty(str, _get_sound_file, _set_sound_file, notify=settingsChanged)

    def _get_sound_seconds(self) -> int:
        return self.sound_seconds

    def _set_sound_seconds(self, value: int) -> None:
        self.sound_seconds = value
        self.settingsChanged.emit()

    soundSeconds = pyqtProperty(int, _get_sound_seconds, _set_sound_seconds, notify=settingsChanged)

    def _get_sound_interval(self) -> int:
        return self.sound_interval

    def _set_sound_interval(self, value: int) -> None:
        self.sound_interval = max(value, 500)
        self.settingsChanged.emit()

    soundInterval = pyqtProperty(int, _get_sound_interval, _set_sound_interval, notify=settingsChanged)

    @pyqtSlot(int, int, int, "QVariantList", str)
    def saveAlarm(self, alarm_id: int, hour: int, minute: int, days: list[Any], name: str) -> None:
        """Adds an alarm when the id is 0."""
        self._service.save_alarm(alarm_id, hour, minute, sorted(int(day) for day in days), name)

    @pyqtSlot(int)
    def removeAlarm(self, alarm_id: int) -> None:
        self._service.remove_alarm(alarm_id)

    @pyqtSlot(int, bool)
    def turnAlarm(self, alarm_id: int, on: bool) -> None:
        self._service.turn_alarm(alarm_id, on)

    @pyqtSlot(int, str)
    def runTimer(self, seconds: int, name: str) -> None:
        if seconds > 0:
            self._service.run_timer(seconds, name)

    @pyqtSlot(int)
    def pauseTimer(self, timer_id: int) -> None:
        self._service.pause_timer(timer_id)

    @pyqtSlot(int)
    def resumeTimer(self, timer_id: int) -> None:
        self._service.resume_timer(timer_id)

    @pyqtSlot(int)
    def cancelTimer(self, timer_id: int) -> None:
        self._service.cancel_timer(timer_id)

    @pyqtSlot()
    def stop(self) -> None:
        self._service.stop()

    @pyqtSlot(int)
    def snooze(self, minutes: int) -> None:
        self._service.snooze(minutes)
