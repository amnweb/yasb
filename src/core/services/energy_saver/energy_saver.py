import ctypes
import logging
from ctypes import byref, c_uint64, sizeof
from ctypes.wintypes import DWORD, ULONG

from PyQt6.QtCore import QObject, QTimer, pyqtSignal, pyqtSlot

from core.utils.qml import qml_property
from core.utils.win32.bindings.kernel32 import GetSystemPowerStatus, LocalFree
from core.utils.win32.bindings.ntdll import NtQueryWnfStateData, RtlPublishWnfStateData
from core.utils.win32.bindings.powrprof import PowerGetActiveScheme, PowerReadDCValueIndex
from core.utils.win32.constants import (
    AC_LINE_ONLINE,
    ERROR_SUCCESS,
    GUID_ENERGY_SAVER_BATTERY_THRESHOLD,
    GUID_ENERGY_SAVER_SUBGROUP,
)
from core.utils.win32.structs import GUID, SYSTEM_POWER_STATUS
from core.utils.win32.undocumented import (
    ENERGY_SAVER_OVERRIDE_AUTOMATIC,
    ENERGY_SAVER_OVERRIDE_OFF,
    ENERGY_SAVER_OVERRIDE_ON,
    ENERGY_SAVER_STATE_ON,
    WNF_PO_ENERGY_SAVER_OVERRIDE,
    WNF_PO_ENERGY_SAVER_STATE,
    WNF_PO_ENERGY_SAVER_STATE_V2,
)

# One read takes a few microseconds
READ_INTERVAL_MS = 1000
# How long Windows gets to apply a change before it is read back
APPLY_DELAY_MS = 500


class EnergySaver(QObject):
    """Windows' energy saver, which was battery saver before Windows 11 24H2, shared by the QML engine."""

    activeChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._active = False
        # Each read starts it again
        self._timer = QTimer(self)
        self._timer.setSingleShot(True)
        self._timer.timeout.connect(self._read)
        self._read()

    @qml_property(bool, notify=activeChanged)
    def active(self) -> bool:
        return self._active

    @pyqtSlot(bool)
    def setActive(self, on: bool) -> None:
        self._switch(on)
        self._timer.start(APPLY_DELAY_MS)

    def _read(self) -> None:
        self._timer.start(READ_INTERVAL_MS)
        active = self._is_on()
        if active != self._active:
            self._active = active
            self.activeChanged.emit()

    def _is_on(self) -> bool:
        # 24H2 has its own state, and can leave the old one at off while energy saver is on
        state = self._read_wnf_state(WNF_PO_ENERGY_SAVER_STATE_V2)
        if state is not None:
            return state != 0
        return bool((self._read_wnf_state(WNF_PO_ENERGY_SAVER_STATE) or 0) & ENERGY_SAVER_STATE_ON)

    def _switch(self, on: bool) -> None:
        """Ask Windows to turn energy saver on or off. Windows applies it a moment later."""
        status = SYSTEM_POWER_STATUS()
        if not GetSystemPowerStatus(byref(status)):
            return

        try:
            on_battery = status.ACLineStatus != AC_LINE_ONLINE
            automatic = on_battery and status.BatteryLifePercent <= self._threshold()
            # Override Windows only when it would choose otherwise, or it would stop turning on at low charge
            if on == automatic:
                override = ENERGY_SAVER_OVERRIDE_AUTOMATIC
            else:
                override = ENERGY_SAVER_OVERRIDE_ON if on else ENERGY_SAVER_OVERRIDE_OFF
            value = DWORD(override)
            result = RtlPublishWnfStateData(WNF_PO_ENERGY_SAVER_OVERRIDE, None, byref(value), sizeof(value), None)
            if result != 0:
                logging.warning("Could not change energy saver, status: 0x%08X", result & 0xFFFFFFFF)
        except OSError as e:
            logging.warning("Could not change energy saver: %s", e)

    @staticmethod
    def _threshold() -> int:
        """The charge, in percent, at which Windows turns energy saver on by itself."""
        scheme = ctypes.POINTER(GUID)()
        result = PowerGetActiveScheme(None, byref(scheme))
        if result != ERROR_SUCCESS:
            raise ctypes.WinError(result)
        try:
            threshold = DWORD()
            result = PowerReadDCValueIndex(
                None,
                byref(scheme.contents),
                byref(GUID_ENERGY_SAVER_SUBGROUP),
                byref(GUID_ENERGY_SAVER_BATTERY_THRESHOLD),
                byref(threshold),
            )
            if result != ERROR_SUCCESS:
                raise ctypes.WinError(result)
            return threshold.value
        finally:
            LocalFree(scheme)

    @staticmethod
    def _read_wnf_state(state_name: int) -> int | None:
        """The first DWORD of a WNF state, or None when this Windows doesn't have it."""
        data = (DWORD * 2)()
        size = ULONG(sizeof(data))
        result = NtQueryWnfStateData(byref(c_uint64(state_name)), None, None, byref(ULONG()), data, byref(size))
        return data[0] if result == 0 and size.value >= sizeof(DWORD) else None
