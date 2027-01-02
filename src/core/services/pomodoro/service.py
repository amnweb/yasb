"""Pomodoro focus/break timer service exposed to QML."""

from PyQt6.QtCore import QObject, QTimer, pyqtProperty, pyqtSignal, pyqtSlot

from core.utils.qml import qml_property

VALID_MODES = ("work", "shortBreak", "longBreak")


def format_seconds(total_seconds: int) -> str:
    """Format a non-negative second count as MM:SS or H:MM:SS."""
    clamped = max(0, total_seconds)
    minutes, seconds = divmod(clamped, 60)
    hours, minutes = divmod(minutes, 60)
    if hours > 0:
        return f"{hours}:{minutes:02d}:{seconds:02d}"
    return f"{minutes:02d}:{seconds:02d}"


class PomodoroTimer(QObject):
    """Pomodoro timer with configurable durations and zero idle timer polling."""

    runningChanged = pyqtSignal()
    modeChanged = pyqtSignal()
    secondsLeftChanged = pyqtSignal()
    completedSessionsChanged = pyqtSignal()
    configChanged = pyqtSignal()
    sessionFinished = pyqtSignal(str, str)

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._work_duration = 25
        self._short_break_duration = 5
        self._long_break_duration = 15
        self._long_break_interval = 4
        self._auto_start = True

        self._running = False
        self._mode = "work"
        self._seconds_left = self._work_duration * 60
        self._completed_sessions = 0

        self._timer = QTimer(self)
        self._timer.setInterval(1000)
        self._timer.timeout.connect(self._tick)

    def _duration_for(self, mode: str) -> int:
        if mode == "shortBreak":
            return self._short_break_duration * 60
        if mode == "longBreak":
            return self._long_break_duration * 60
        return self._work_duration * 60

    def _set_running(self, value: bool) -> None:
        if value == self._running:
            return
        self._running = value
        if value:
            self._timer.start()
        else:
            self._timer.stop()
        self.runningChanged.emit()

    def _advance_phase(self, *, auto_continue: bool, completed: bool) -> str:
        finished_mode = self._mode
        if finished_mode == "work":
            if completed:
                self._completed_sessions += 1
                self.completedSessionsChanged.emit()
            if completed and self._completed_sessions > 0 and self._completed_sessions % self._long_break_interval == 0:
                next_mode = "longBreak"
            else:
                next_mode = "shortBreak"
        else:
            next_mode = "work"

        self._mode = next_mode
        self._seconds_left = self._duration_for(next_mode)
        self.modeChanged.emit()
        self.secondsLeftChanged.emit()

        if not auto_continue:
            self._set_running(False)
        return finished_mode

    def _tick(self) -> None:
        if not self._running:
            return
        if self._seconds_left > 1:
            self._seconds_left -= 1
            self.secondsLeftChanged.emit()
            return
        finished_mode = self._advance_phase(auto_continue=self._auto_start, completed=True)
        self.sessionFinished.emit(finished_mode, self._mode)

    def _set_mode_duration(self, attr: str, mode: str, minutes: int) -> tuple[bool, bool]:
        clamped = max(1, minutes)
        if clamped == getattr(self, attr):
            return False, False
        setattr(self, attr, clamped)
        seconds_changed = False
        if self._mode == mode:
            target = clamped * 60
            if not self._running or self._seconds_left > target:
                self._seconds_left = target
            seconds_changed = True
        return True, seconds_changed

    @pyqtProperty(int, notify=configChanged)
    def workDuration(self) -> int:
        return self._work_duration

    @workDuration.setter
    def workDuration(self, minutes: int) -> None:
        changed, seconds_changed = self._set_mode_duration("_work_duration", "work", minutes)
        if not changed:
            return
        if seconds_changed:
            self.secondsLeftChanged.emit()
        self.configChanged.emit()

    @pyqtProperty(int, notify=configChanged)
    def shortBreakDuration(self) -> int:
        return self._short_break_duration

    @shortBreakDuration.setter
    def shortBreakDuration(self, minutes: int) -> None:
        changed, seconds_changed = self._set_mode_duration("_short_break_duration", "shortBreak", minutes)
        if not changed:
            return
        if seconds_changed:
            self.secondsLeftChanged.emit()
        self.configChanged.emit()

    @pyqtProperty(int, notify=configChanged)
    def longBreakDuration(self) -> int:
        return self._long_break_duration

    @longBreakDuration.setter
    def longBreakDuration(self, minutes: int) -> None:
        changed, seconds_changed = self._set_mode_duration("_long_break_duration", "longBreak", minutes)
        if not changed:
            return
        if seconds_changed:
            self.secondsLeftChanged.emit()
        self.configChanged.emit()

    @pyqtProperty(int, notify=configChanged)
    def longBreakInterval(self) -> int:
        return self._long_break_interval

    @longBreakInterval.setter
    def longBreakInterval(self, interval: int) -> None:
        clamped = max(1, interval)
        if clamped == self._long_break_interval:
            return
        self._long_break_interval = clamped
        self.configChanged.emit()

    @pyqtProperty(bool, notify=configChanged)
    def autoStart(self) -> bool:
        return self._auto_start

    @autoStart.setter
    def autoStart(self, enabled: bool) -> None:
        if enabled == self._auto_start:
            return
        self._auto_start = enabled
        self.configChanged.emit()

    @qml_property(bool, notify=runningChanged)
    def running(self) -> bool:
        return self._running

    @qml_property(str, notify=modeChanged)
    def mode(self) -> str:
        return self._mode

    @qml_property(int, notify=secondsLeftChanged)
    def secondsLeft(self) -> int:
        return self._seconds_left

    @qml_property(int, notify=completedSessionsChanged)
    def completedSessions(self) -> int:
        return self._completed_sessions

    @qml_property(str, notify=secondsLeftChanged)
    def formattedTime(self) -> str:
        return format_seconds(self._seconds_left)

    @qml_property(float, notify=secondsLeftChanged)
    def progress(self) -> float:
        total = self._duration_for(self._mode)
        if total <= 0:
            return 0.0
        return max(0.0, min(1.0, (total - self._seconds_left) / total))

    @pyqtSlot(int, int, int, int, bool)
    def configure(
        self,
        work_duration: int,
        short_break_duration: int,
        long_break_duration: int,
        long_break_interval: int,
        auto_start: bool,
    ) -> None:
        """Apply all timer settings in a single call."""
        c1, s1 = self._set_mode_duration("_work_duration", "work", work_duration)
        c2, s2 = self._set_mode_duration("_short_break_duration", "shortBreak", short_break_duration)
        c3, s3 = self._set_mode_duration("_long_break_duration", "longBreak", long_break_duration)

        clamped_interval = max(1, long_break_interval)
        c4 = clamped_interval != self._long_break_interval
        if c4:
            self._long_break_interval = clamped_interval

        c5 = auto_start != self._auto_start
        if c5:
            self._auto_start = auto_start

        if s1 or s2 or s3:
            self.secondsLeftChanged.emit()
        if c1 or c2 or c3 or c4 or c5:
            self.configChanged.emit()

    @pyqtSlot()
    def start(self) -> None:
        """Start or resume the timer."""
        self._set_running(True)

    @pyqtSlot()
    def pause(self) -> None:
        """Pause the timer and stop polling."""
        self._set_running(False)

    @pyqtSlot()
    def toggle(self) -> None:
        """Toggle between running and paused."""
        self._set_running(not self._running)

    @pyqtSlot()
    def reset(self) -> None:
        """Stop the timer and reset to initial work session state."""
        self._set_running(False)
        if self._mode != "work":
            self._mode = "work"
            self.modeChanged.emit()
        if self._completed_sessions != 0:
            self._completed_sessions = 0
            self.completedSessionsChanged.emit()
        target = self._work_duration * 60
        if self._seconds_left != target:
            self._seconds_left = target
            self.secondsLeftChanged.emit()

    @pyqtSlot()
    def skip(self) -> None:
        """Advance immediately to the next phase without counting an unfinished work session as completed."""
        self._advance_phase(auto_continue=self._running, completed=False)
