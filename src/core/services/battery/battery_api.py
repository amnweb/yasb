"""
Windows Battery API
"""

import atexit
import ctypes
import logging
import sys
import threading
from ctypes import byref, c_long, c_void_p, create_string_buffer, sizeof, wstring_at
from ctypes.wintypes import DWORD, HANDLE, ULONG
from dataclasses import dataclass

from core.utils.win32.bindings.kernel32 import (
    CloseHandle,
    CreateFile,
    DeviceIoControl,
    GetSystemPowerStatus,
    LocalFree,
)
from core.utils.win32.bindings.ntdll import RtlPublishWnfStateData
from core.utils.win32.bindings.powrprof import (
    PowerGetActiveScheme,
    PowerReadDCValueIndex,
    PowerSettingRegisterNotification,
    PowerSettingUnregisterNotification,
)
from core.utils.win32.bindings.setupapi import (
    SetupDiDestroyDeviceInfoList,
    SetupDiEnumDeviceInterfaces,
    SetupDiGetClassDevs,
    SetupDiGetDeviceInterfaceDetail,
)
from core.utils.win32.constants import (
    AC_LINE_ONLINE,
    BATTERY_CHARGING,
    BATTERY_FLAG_CHARGING,
    BATTERY_FLAG_NO_BATTERY,
    BATTERY_INFO_LEVEL_INFORMATION,
    BATTERY_INFO_LEVEL_TEMPERATURE,
    BATTERY_LIFE_UNKNOWN,
    BATTERY_PERCENTAGE_UNKNOWN,
    BATTERY_UNKNOWN_CAPACITY,
    BATTERY_UNKNOWN_RATE,
    BATTERY_UNKNOWN_VOLTAGE,
    DEVICE_NOTIFY_CALLBACK,
    DIGCF_DEVICEINTERFACE,
    DIGCF_PRESENT,
    ERROR_SUCCESS,
    FILE_ATTRIBUTE_NORMAL,
    FILE_SHARE_READ,
    FILE_SHARE_WRITE,
    GENERIC_READ,
    GENERIC_WRITE,
    GUID_DEVCLASS_BATTERY,
    GUID_ENERGY_SAVER_BATTERY_THRESHOLD,
    GUID_ENERGY_SAVER_STATUS,
    GUID_ENERGY_SAVER_SUBGROUP,
    INVALID_HANDLE_VALUE,
    IOCTL_BATTERY_QUERY_INFORMATION,
    IOCTL_BATTERY_QUERY_STATUS,
    IOCTL_BATTERY_QUERY_TAG,
    OPEN_EXISTING,
    SYSTEM_STATUS_FLAG_POWER_SAVING_ON,
)
from core.utils.win32.structs import (
    BATTERY_INFORMATION,
    BATTERY_QUERY_INFORMATION,
    BATTERY_STATUS,
    BATTERY_WAIT_STATUS,
    DEVICE_NOTIFY_CALLBACK_ROUTINE,
    DEVICE_NOTIFY_SUBSCRIBE_PARAMETERS,
    GUID,
    POWERBROADCAST_SETTING,
    SP_DEVICE_INTERFACE_DATA,
    SP_DEVICE_INTERFACE_DETAIL_DATA_W,
    SYSTEM_POWER_STATUS,
)
from core.utils.win32.typecheck import CPointer
from core.utils.win32.undocumented import (
    ENERGY_SAVER_OVERRIDE_AUTOMATIC,
    ENERGY_SAVER_OVERRIDE_OFF,
    ENERGY_SAVER_OVERRIDE_ON,
    WNF_PO_ENERGY_SAVER_OVERRIDE,
)

# BatteryData.time_remaining when there is no estimate in seconds
POWER_TIME_UNKNOWN = -1
POWER_TIME_UNLIMITED = -2

# Windows 11 24H2, the first with GUID_ENERGY_SAVER_STATUS
ENERGY_SAVER_STATUS_BUILD = 26100


@dataclass
class BatteryExtendedInfo:
    """Extended battery information from IOCTL queries."""

    rate: float | None = None
    voltage: float | None = None
    capacity: int | None = None
    full_capacity: int | None = None
    designed_capacity: int | None = None
    temperature: float | None = None
    cycle_count: int | None = None
    chemistry: str | None = None
    is_charging: bool | None = None


@dataclass
class BatteryData:
    """Complete battery information."""

    percent: int
    is_charging: bool
    power_plugged: bool
    time_remaining: int
    rate: float | None
    voltage: float | None
    capacity: int | None
    full_capacity: int | None
    designed_capacity: int | None
    temperature: float | None
    cycle_count: int | None
    chemistry: str | None
    health_percent: float | None


class BatteryAPI:
    """
    Singleton class to access battery information
    """

    _instance: BatteryAPI | None = None
    _initialized: bool = False

    def __new__(cls) -> BatteryAPI:
        if cls._instance is None:
            cls._instance = super().__new__(cls)
        return cls._instance

    def __init__(self):
        if BatteryAPI._initialized:
            return
        BatteryAPI._initialized = True

        self._battery_guid = GUID()
        self._battery_guid.Data1 = GUID_DEVCLASS_BATTERY[0]
        self._battery_guid.Data2 = GUID_DEVCLASS_BATTERY[1]
        self._battery_guid.Data3 = GUID_DEVCLASS_BATTERY[2]
        for i, b in enumerate(GUID_DEVCLASS_BATTERY[3]):
            self._battery_guid.Data4[i] = b

        self._device_path: str | None = None
        self._last_error_logged: bool = False

        self._energy_saver = False
        self._energy_saver_known = threading.Event()
        # Windows keeps calling this, so it lives as long as the service
        self._energy_saver_subscription: DEVICE_NOTIFY_SUBSCRIBE_PARAMETERS | None = None

    @classmethod
    def instance(cls) -> BatteryAPI:
        """Get the singleton instance."""
        if cls._instance is None:
            cls._instance = cls()
        return cls._instance

    def _get_battery_device_path(self) -> str | None:
        """Get the device path for the first battery."""
        if self._device_path:
            return self._device_path

        h_dev_info = SetupDiGetClassDevs(byref(self._battery_guid), None, None, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE)

        if h_dev_info == INVALID_HANDLE_VALUE:
            return None

        try:
            interface_data = SP_DEVICE_INTERFACE_DATA()
            interface_data.cbSize = sizeof(SP_DEVICE_INTERFACE_DATA)

            if not SetupDiEnumDeviceInterfaces(h_dev_info, None, byref(self._battery_guid), 0, byref(interface_data)):
                return None

            required_size = DWORD(0)
            SetupDiGetDeviceInterfaceDetail(h_dev_info, byref(interface_data), None, 0, byref(required_size), None)

            if required_size.value == 0:
                return None

            buffer_size = required_size.value
            buffer = create_string_buffer(buffer_size)

            detail_data = ctypes.cast(buffer, ctypes.POINTER(SP_DEVICE_INTERFACE_DETAIL_DATA_W))
            detail_data.contents.cbSize = 8 if sizeof(c_void_p) == 8 else 6

            if not SetupDiGetDeviceInterfaceDetail(h_dev_info, byref(interface_data), buffer, buffer_size, None, None):
                return None

            path_offset = 4
            device_path = wstring_at(ctypes.addressof(buffer) + path_offset)
            self._device_path = device_path
            return device_path

        finally:
            SetupDiDestroyDeviceInfoList(h_dev_info)

    def _get_basic_status(self) -> tuple[int, bool, bool, int] | None:
        """Get basic battery status from GetSystemPowerStatus."""
        status = SYSTEM_POWER_STATUS()
        if not GetSystemPowerStatus(byref(status)):
            return None

        if (status.BatteryFlag & BATTERY_FLAG_NO_BATTERY) or status.BatteryLifePercent == BATTERY_PERCENTAGE_UNKNOWN:
            return None

        percent = int(status.BatteryLifePercent)
        power_plugged = status.ACLineStatus == AC_LINE_ONLINE
        is_charging = bool(status.BatteryFlag & BATTERY_FLAG_CHARGING)

        if status.BatteryLifeTime == BATTERY_LIFE_UNKNOWN:
            time_remaining = POWER_TIME_UNLIMITED if power_plugged else POWER_TIME_UNKNOWN
        else:
            time_remaining = int(status.BatteryLifeTime)

        return percent, is_charging, power_plugged, time_remaining

    def _get_extended_info(self, device_path: str) -> BatteryExtendedInfo:
        """Get extended battery info via IOCTL."""
        result = BatteryExtendedInfo()

        h_battery = CreateFile(
            device_path,
            GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            None,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            None,
        )

        if h_battery == INVALID_HANDLE_VALUE:
            return result

        try:
            bytes_returned = DWORD(0)
            wait_timeout = ULONG(0)
            battery_tag = ULONG(0)

            if not DeviceIoControl(
                h_battery,
                IOCTL_BATTERY_QUERY_TAG,
                byref(wait_timeout),
                sizeof(wait_timeout),
                byref(battery_tag),
                sizeof(battery_tag),
                byref(bytes_returned),
                None,
            ):
                return result

            if battery_tag.value == 0:
                return result

            query_info = BATTERY_QUERY_INFORMATION()
            query_info.BatteryTag = battery_tag.value
            query_info.InformationLevel = BATTERY_INFO_LEVEL_INFORMATION
            query_info.AtRate = 0

            battery_info = BATTERY_INFORMATION()
            if DeviceIoControl(
                h_battery,
                IOCTL_BATTERY_QUERY_INFORMATION,
                byref(query_info),
                sizeof(query_info),
                byref(battery_info),
                sizeof(battery_info),
                byref(bytes_returned),
                None,
            ):
                if battery_info.DesignedCapacity != BATTERY_UNKNOWN_CAPACITY:
                    result.designed_capacity = battery_info.DesignedCapacity
                if battery_info.FullChargedCapacity != BATTERY_UNKNOWN_CAPACITY:
                    result.full_capacity = battery_info.FullChargedCapacity
                if battery_info.CycleCount > 0:
                    result.cycle_count = battery_info.CycleCount

                chemistry = battery_info.Chemistry.decode("ascii", errors="ignore").strip("\x00")
                if chemistry:
                    result.chemistry = chemistry

            # Query battery status (rate, voltage, current capacity)
            wait_status = BATTERY_WAIT_STATUS()
            wait_status.BatteryTag = battery_tag.value
            wait_status.Timeout = 0
            wait_status.PowerState = 0
            wait_status.LowCapacity = 0
            wait_status.HighCapacity = 0xFFFFFFFF

            battery_status = BATTERY_STATUS()
            if DeviceIoControl(
                h_battery,
                IOCTL_BATTERY_QUERY_STATUS,
                byref(wait_status),
                sizeof(wait_status),
                byref(battery_status),
                sizeof(battery_status),
                byref(bytes_returned),
                None,
            ):
                result.is_charging = bool(battery_status.PowerState & BATTERY_CHARGING)

                if battery_status.Rate != BATTERY_UNKNOWN_RATE:
                    rate_mw = c_long(battery_status.Rate).value
                    result.rate = rate_mw / 1000.0  # mW to W

                if battery_status.Voltage != BATTERY_UNKNOWN_VOLTAGE:
                    result.voltage = battery_status.Voltage / 1000.0  # mV to V

                if battery_status.Capacity != BATTERY_UNKNOWN_CAPACITY:
                    result.capacity = battery_status.Capacity

            # Query temperature if supported
            query_info.InformationLevel = BATTERY_INFO_LEVEL_TEMPERATURE
            temperature = ULONG(0)
            if DeviceIoControl(
                h_battery,
                IOCTL_BATTERY_QUERY_INFORMATION,
                byref(query_info),
                sizeof(query_info),
                byref(temperature),
                sizeof(temperature),
                byref(bytes_returned),
                None,
            ):
                if temperature.value > 0:
                    # Temperature is in tenths of Kelvin
                    kelvin = temperature.value / 10.0
                    celsius = kelvin - 273.15
                    if -40 <= celsius <= 100:  # Sanity check
                        result.temperature = round(celsius, 1)

        except Exception as e:
            if not self._last_error_logged:
                logging.warning("Error getting extended battery info: %s", e)
                self._last_error_logged = True
        finally:
            CloseHandle(h_battery)

        return result

    def get_status(self) -> BatteryData | None:
        """
        Get comprehensive battery status.

        Returns:
            BatteryData with all available information, or None if no battery.
        """
        basic = self._get_basic_status()
        if basic is None:
            return None

        percent, is_charging, power_plugged, time_remaining = basic

        device_path = self._get_battery_device_path()
        if device_path:
            extended = self._get_extended_info(device_path)
        else:
            extended = BatteryExtendedInfo()

        if extended.is_charging is not None:
            is_charging = extended.is_charging

        health_percent = None
        if extended.full_capacity and extended.designed_capacity:
            if extended.designed_capacity > 0:
                health_percent = round((extended.full_capacity / extended.designed_capacity) * 100, 1)

        return BatteryData(
            percent=percent,
            is_charging=is_charging,
            power_plugged=power_plugged,
            time_remaining=time_remaining,
            rate=extended.rate,
            voltage=extended.voltage,
            capacity=extended.capacity,
            full_capacity=extended.full_capacity,
            designed_capacity=extended.designed_capacity,
            temperature=extended.temperature,
            cycle_count=extended.cycle_count,
            chemistry=extended.chemistry,
            health_percent=health_percent,
        )

    @staticmethod
    def _energy_saver_threshold() -> int:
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

    def _watch_energy_saver(self) -> None:
        """Subscribe to the energy saver status. Windows sends the current one first, then every change."""
        callback = DEVICE_NOTIFY_CALLBACK_ROUTINE(self._receive_energy_saver)
        self._energy_saver_subscription = DEVICE_NOTIFY_SUBSCRIBE_PARAMETERS(callback, None)
        handle = HANDLE()
        result = PowerSettingRegisterNotification(
            byref(GUID_ENERGY_SAVER_STATUS),
            DEVICE_NOTIFY_CALLBACK,
            byref(self._energy_saver_subscription),
            byref(handle),
        )
        if result != ERROR_SUCCESS:
            logging.warning("Could not watch energy saver: %s", ctypes.FormatError(result).strip())
            return
        atexit.register(PowerSettingUnregisterNotification, handle)
        self._energy_saver_known.wait(0.1)

    def _receive_energy_saver(self, _context: int | None, _type: int, setting: CPointer[POWERBROADCAST_SETTING]) -> int:
        # Runs on a Windows thread. 0 is off, 1 standard and 2 high savings
        self._energy_saver = setting.contents.Data[0] != 0
        self._energy_saver_known.set()
        return ERROR_SUCCESS

    def is_energy_saver_on(self) -> bool:
        """Check if energy saver is on. Windows 11 24H2 and later also have it when plugged in or without a battery."""
        if sys.getwindowsversion().build >= ENERGY_SAVER_STATUS_BUILD:
            if self._energy_saver_subscription is None:
                self._watch_energy_saver()
            return self._energy_saver

        status = SYSTEM_POWER_STATUS()
        if not GetSystemPowerStatus(byref(status)):
            return False
        return status.SystemStatusFlag == SYSTEM_STATUS_FLAG_POWER_SAVING_ON

    def set_energy_saver(self, on: bool) -> None:
        """Ask Windows to turn energy saver on or off. Windows applies it a moment later."""
        status = SYSTEM_POWER_STATUS()
        if not GetSystemPowerStatus(byref(status)):
            return

        try:
            on_battery = status.ACLineStatus != AC_LINE_ONLINE
            automatic = on_battery and status.BatteryLifePercent <= self._energy_saver_threshold()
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

    def is_available(self) -> bool:
        """Check if a battery is present in the system."""
        status = SYSTEM_POWER_STATUS()
        if not GetSystemPowerStatus(byref(status)):
            return False
        return not (
            (status.BatteryFlag & BATTERY_FLAG_NO_BATTERY) or status.BatteryLifePercent == BATTERY_PERCENTAGE_UNKNOWN
        )
