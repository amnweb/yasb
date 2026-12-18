"""Windows' own record of the battery, the one Settings shows: its charge over time, and how much each app used.

Windows keeps about a week of it. The queries wait for a Windows service, so they run on worker threads.
"""

import ctypes
import os
import re
from collections import Counter
from collections.abc import Callable, Generator, Iterable
from contextlib import contextmanager
from ctypes import POINTER, byref, c_ulonglong
from ctypes.wintypes import DWORD
from datetime import UTC, datetime, timedelta
from functools import partial
from itertools import zip_longest
from typing import Any, ClassVar, cast

from PyQt6 import sip
from PyQt6.QtCore import QObject, QTimer, pyqtProperty, pyqtSignal, pyqtSlot

from core.utils.icons.image_provider import icon_url
from core.utils.icons.service import IconService
from core.utils.icons.sources import AppIcon, FileIcon, IconSource
from core.utils.qml import qml_property
from core.utils.win32.bindings.kernel32 import QueryDosDevice
from core.utils.win32.bindings.ole32 import CoInitialize, CoUninitialize
from core.utils.win32.bindings.srumapi import SrumLibrary
from core.utils.win32.bindings.version import get_version_strings
from core.utils.win32.constants import ERROR_SUCCESS
from core.utils.win32.structs import SRU_STATS_RECORD, SRU_STATS_RECORD_SET, SYSTEMTIME
from core.utils.win32.undocumented import (
    SRU_CHARGE,
    SRU_CHARGE_CAPACITY,
    SRU_CHARGE_FLAGS,
    SRU_CHARGE_FULL_CAPACITY,
    SRU_CHARGE_STATE,
    SRU_CHARGE_TIME,
    SRU_ENERGY,
    SRU_ENERGY_FLAGS,
    SRU_ENERGY_ON_BATTERY,
)
from core.utils.win32.utils import get_package_app
from core.utils.worker import run_in_worker

type Entries = list[dict[str, Any]]

MAX_HOURS = 7 * 24
# Apps below this percentage would show as 0.0
MIN_PERCENT = 0.05
# 1970 as a FILETIME, which counts 100 ns steps since 1601
UNIX_EPOCH = 116444736000000000
# Windows records the charge at least once an hour while the PC runs, so a longer gap means it was off
LONGEST_GAP = 61 * 60 * 10_000_000


def _system_time(time: datetime) -> SYSTEMTIME:
    return SYSTEMTIME(time.year, time.month, 0, time.day, time.hour, time.minute, time.second)


@contextmanager
def _query(provider: int, flags: int, hours: int) -> Generator[tuple[SrumLibrary, Iterable[SRU_STATS_RECORD]]]:
    """The records of the last hours, freed on exit."""
    now = datetime.now(UTC)
    CoInitialize()
    try:
        library = SrumLibrary()
        found = POINTER(SRU_STATS_RECORD_SET)()
        start, end = _system_time(now - timedelta(hours=hours)), _system_time(now)
        result = library.SruQueryStats(provider, byref(start), byref(end), flags, byref(found))
        if result != ERROR_SUCCESS:
            raise ctypes.WinError(result)
        try:
            yield library, found.contents.Records[: found.contents.Count] if found else ()
        finally:
            library.SruFreeRecordSet(found)
    finally:
        CoUninitialize()


def read_levels(hours: int) -> Entries:
    """The battery's charge each time Windows recorded it, oldest first."""
    readings: list[tuple[int, int, int, int]] = []
    with _query(SRU_CHARGE, SRU_CHARGE_FLAGS, hours) as (_, records):
        for record in records:
            # A field of type 0 only fills the lower half of its value
            fields = {
                field.Id: field.Value if field.Type else field.Value & 0xFFFFFFFF
                for field in record.Fields[: record.FieldCount]
            }
            if fields[SRU_CHARGE_FULL_CAPACITY]:
                readings.append(
                    (
                        fields[SRU_CHARGE_TIME],
                        fields[SRU_CHARGE_STATE],
                        fields[SRU_CHARGE_CAPACITY],
                        fields[SRU_CHARGE_FULL_CAPACITY],
                    )
                )
    readings.sort()

    levels: Entries = []
    for (time, state, capacity, full_capacity), following in zip_longest(readings, readings[1:]):
        # The upper byte is the new state: 1 and 2 are active, 3 and 4 standby, and the odd ones plugged in.
        # The lower byte is the state before it, 0 after the PC started or woke up
        power = state >> 8
        went_off = following is not None and (not following[1] & 0xFF or following[0] - time > LONGEST_GAP)
        levels.append(
            {
                "stamp": (time - UNIX_EPOCH) // 10000,
                "percent": min(100, round(capacity / full_capacity * 100)),
                "pluggedIn": power % 2 == 1,
                "state": "off" if went_off else "active" if power <= 2 else "standby",
            }
        )
    return levels


def _describe(app_id: str, drives: dict[str, str]) -> tuple[str, IconSource | None]:
    """The name and icon of an app, which Windows records as a full package name or as the device path of its exe."""
    parts = app_id.split("_")
    if len(parts) == 5 and "\\" not in app_id:
        name, aumid = get_package_app(f"{parts[0]}_{parts[4]}")
        return name or parts[0], AppIcon(aumid) if aumid else None

    # Services add their group and name, as in svchost.exe [UnistackSvcGroup] [CDPUserSvc]
    *device, path = re.sub(r"( \[[^\\]*\])+$", "", app_id).split("\\", 3)
    drive = drives.get("\\".join(device))
    if drive is None:
        return os.path.basename(path), None
    path = f"{drive}\\{path}"
    name = get_version_strings(path, ("FileDescription",)).get("FileDescription")
    return name or os.path.basename(path), FileIcon(path)


def read_apps(hours: int, include_plugged_in: bool) -> Entries:
    """The apps with their share of the energy used on battery, or of all energy used, the biggest first."""
    used: Counter[str] = Counter()
    state, components, count = DWORD(), DWORD(), DWORD()
    energies = POINTER(c_ulonglong)()
    answers = byref(state), byref(components), byref(count), byref(energies)
    with _query(SRU_ENERGY, SRU_ENERGY_FLAGS, hours) as (library, records):
        for record in records:
            result = library.SruRetrieveEnergyRecord(byref(record), *answers)
            if result == ERROR_SUCCESS and (include_plugged_in or state.value & SRU_ENERGY_ON_BATTERY):
                used[record.AppId or ""] += sum(energies[: count.value])

    total = used.total()
    if not total:
        return []
    drives = {device: root[:2] for root in os.listdrives() if (device := QueryDosDevice(root[:2]))}
    # By name, as an app has one ID for each of its versions
    apps: dict[str, dict[str, Any]] = {}
    for app_id, energy in used.most_common():
        percent = energy / total * 100
        if percent < MIN_PERCENT:
            break
        name, icon = _describe(app_id, drives)
        app = apps.setdefault(name, {"name": name, "percent": 0.0, "icon": icon_url(icon, 0) if icon else ""})
        app["percent"] += percent
    for app in apps.values():
        app["percent"] = round(app["percent"], 1)
    return sorted(apps.values(), key=lambda app: app["percent"], reverse=True)


class BatteryHistory(QObject):
    """The battery's last hours, read when created, when a setting changes and on refresh()."""

    hoursChanged = pyqtSignal()
    includePluggedInChanged = pyqtSignal()
    levelsChanged = pyqtSignal()
    appsChanged = pyqtSignal()
    stateChanged = pyqtSignal()
    iconsChanged = pyqtSignal()

    # The last answers by hours, and by includePluggedIn for the apps, shown while new ones are read. Shared, as a
    # popup's own object is gone once it closes
    _cached_levels: ClassVar[dict[tuple[int, ...], Entries]] = {}
    _cached_apps: ClassVar[dict[tuple[int, ...], Entries]] = {}

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._hours = 24
        self._include_plugged_in = False
        self._levels: Entries = []
        self._apps: Entries = []
        self._error = ""
        # Answers still to come, the levels and the apps. Those to an earlier request are dropped
        self._pending = 2
        self._request = 0
        IconService.instance().icons_changed.connect(self.iconsChanged)

        # QML sets the properties after creating the object, so the first read waits until that is done
        self._start_timer = QTimer(self)
        self._start_timer.setSingleShot(True)
        self._start_timer.setInterval(0)
        self._start_timer.timeout.connect(self._read)
        self._start_timer.start()

    def _get_hours(self) -> int:
        return self._hours

    def _set_hours(self, value: int) -> None:
        value = max(1, min(value, MAX_HOURS))
        if value == self._hours:
            return
        self._hours = value
        self.hoursChanged.emit()
        self._start_timer.start()

    hours = pyqtProperty(int, _get_hours, _set_hours, notify=hoursChanged)

    def _get_include_plugged_in(self) -> bool:
        return self._include_plugged_in

    def _set_include_plugged_in(self, value: bool) -> None:
        if value == self._include_plugged_in:
            return
        self._include_plugged_in = value
        self.includePluggedInChanged.emit()
        self._start_timer.start()

    # Settings only counts what apps used on battery
    includePluggedIn = pyqtProperty(
        bool, _get_include_plugged_in, _set_include_plugged_in, notify=includePluggedInChanged
    )

    @qml_property("QVariantList", notify=levelsChanged)
    def levels(self) -> Entries:
        return self._levels

    @qml_property("QVariantList", notify=appsChanged)
    def apps(self) -> Entries:
        return self._apps

    # Goes up as icons finish loading; an icon URL asks again with it at its end
    @qml_property(int, notify=iconsChanged)
    def iconRevision(self) -> int:
        return IconService.instance().revision

    @qml_property(bool, notify=stateChanged)
    def loading(self) -> bool:
        return self._pending > 0

    @qml_property(str, notify=stateChanged)
    def error(self) -> str:
        return self._error

    @pyqtSlot()
    def refresh(self) -> None:
        if not self._pending:
            self._read()

    def _read(self) -> None:
        self._request += 1
        self._pending = 2
        self._error = ""
        self.stateChanged.emit()
        # Apart, so a chart shows without waiting for the apps, which take longer
        self._ask(read_levels, (self._hours,), self._cached_levels, self._set_levels)
        self._ask(read_apps, (self._hours, self._include_plugged_in), self._cached_apps, self._set_apps)

    def _ask(
        self,
        read: Callable[..., Entries],
        question: tuple[int, ...],
        cache: dict[tuple[int, ...], Entries],
        publish: Callable[[Entries], None],
    ) -> None:
        """Publishes the last answer to the question, if there is one, and then the new one."""
        request = self._request
        if question in cache:
            publish(cache[question])

        def answered(result: object, error: str) -> None:
            if not error:
                # Also when the popup closed meanwhile, for the next time it opens
                cache[question] = cast(Entries, result)
            if sip.isdeleted(self) or request != self._request:
                return
            self._pending -= 1
            if error:
                self._error = error
            else:
                publish(cache[question])
            self.stateChanged.emit()

        run_in_worker(partial(read, *question), answered, "Could not read the battery history.")

    def _set_levels(self, levels: Entries) -> None:
        if levels != self._levels:
            self._levels = levels
            self.levelsChanged.emit()

    def _set_apps(self, apps: Entries) -> None:
        if apps != self._apps:
            self._apps = apps
            self.appsChanged.emit()
