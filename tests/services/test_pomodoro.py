# pyright: reportPrivateUsage=false

from functools import cache
from pathlib import Path

from PyQt6 import sip
from PyQt6.QtCore import QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem

from core.qml_types import register_qml_types
from core.services.pomodoro.service import PomodoroTimer
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item

QML_FILE = (
    Path(__file__).resolve().parents[2] / "src" / "core" / "qml" / "Yasb" / "Widgets" / "Pomodoro" / "Pomodoro.qml"
)


@cache
def _register_pomodoro_qml() -> None:
    register_qml_types()


def test_initial_state_and_no_idle_polling(qapp: QGuiApplication) -> None:
    timer = PomodoroTimer()
    assert not timer.running
    assert timer.mode == "work"
    assert timer.secondsLeft == 25 * 60
    assert timer.completedSessions == 0
    assert timer.formattedTime == "25:00"
    assert not timer._timer.isActive()
    sip.delete(timer)


def test_start_pause_toggle_reset(qapp: QGuiApplication) -> None:
    timer = PomodoroTimer()
    timer.start()
    assert timer.running
    assert timer._timer.isActive()

    timer._tick()
    assert timer.secondsLeft == 25 * 60 - 1
    assert timer.formattedTime == "24:59"

    timer.pause()
    assert not timer.running
    assert not timer._timer.isActive()
    assert timer.secondsLeft == 25 * 60 - 1

    timer.toggle()
    assert timer.running
    timer.toggle()
    assert not timer.running

    timer.reset()
    assert not timer.running
    assert timer.mode == "work"
    assert timer.secondsLeft == 25 * 60
    assert timer.completedSessions == 0
    sip.delete(timer)


def test_phase_transitions_short_and_long_break(qapp: QGuiApplication) -> None:
    timer = PomodoroTimer()
    timer.configure(
        work_duration=1, short_break_duration=2, long_break_duration=10, long_break_interval=2, auto_start=True
    )
    assert timer.secondsLeft == 60

    timer.start()
    # Session 1 finishes -> shortBreak
    timer._seconds_left = 1
    timer._tick()
    assert timer.completedSessions == 1
    assert timer.mode == "shortBreak"
    assert timer.secondsLeft == 2 * 60
    assert timer.running

    # Short break finishes -> work
    timer._seconds_left = 1
    timer._tick()
    assert timer.mode == "work"
    assert timer.secondsLeft == 60

    # Session 2 finishes (interval=2) -> longBreak
    timer._seconds_left = 1
    timer._tick()
    assert timer.completedSessions == 2
    assert timer.mode == "longBreak"
    assert timer.secondsLeft == 10 * 60
    sip.delete(timer)


def test_auto_start_false_pauses_and_skip_advances(qapp: QGuiApplication) -> None:
    timer = PomodoroTimer()
    timer.configure(
        work_duration=1, short_break_duration=5, long_break_duration=15, long_break_interval=4, auto_start=False
    )
    timer.start()
    timer._seconds_left = 1
    timer._tick()
    assert timer.mode == "shortBreak"
    assert not timer.running
    assert not timer._timer.isActive()

    timer.skip()
    assert timer.mode == "work"
    assert timer.secondsLeft == 60
    assert not timer.running

    timer.skip()
    assert timer.completedSessions == 1
    assert timer.mode == "shortBreak"
    assert timer.secondsLeft == 5 * 60
    sip.delete(timer)


def test_pomodoro_qml_loads_and_binds(qapp: QGuiApplication) -> None:
    _register_pomodoro_qml()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []
    engine.warnings.connect(lambda errs: warnings.extend(e.toString() for e in errs))

    component = QQmlComponent(engine, QUrl.fromLocalFile(str(QML_FILE)))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [e.toString() for e in component.errors()]

    label = find_item(widget, "label")
    assert label is not None
    assert "25:00" in label.property("text")
    assert not warnings
    sip.delete(widget)


def test_configure_batches_signals_and_skip_after_long_break(qapp: QGuiApplication) -> None:
    timer = PomodoroTimer()
    config_events: list[int] = []
    seconds_events: list[int] = []
    timer.configChanged.connect(lambda: config_events.append(1))
    timer.secondsLeftChanged.connect(lambda: seconds_events.append(1))

    timer.configure(10, 3, 20, 1, False)
    assert len(config_events) == 1
    assert len(seconds_events) == 1
    assert timer.secondsLeft == 600

    # Identical configure emits nothing
    timer.configure(10, 3, 20, 1, False)
    assert len(config_events) == 1
    assert len(seconds_events) == 1

    # Running duration reduction clamps remaining seconds and updates progress signal
    timer.start()
    timer.workDuration = 5
    assert timer.secondsLeft == 300
    assert len(seconds_events) == 2

    # Complete 1 work session (interval=1) -> longBreak -> skip back to work -> skip should go to shortBreak
    timer._seconds_left = 1
    timer._tick()
    assert timer.mode == "longBreak"
    timer.skip()
    assert timer.mode == "work"
    timer.skip()
    assert timer.mode == "shortBreak"
    sip.delete(timer)
