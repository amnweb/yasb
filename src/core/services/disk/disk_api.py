import ctypes
import logging
import threading
from ctypes import byref, c_byte, create_string_buffer, sizeof, wintypes
from string import ascii_uppercase
from time import monotonic
from typing import NamedTuple

from PyQt6.QtCore import QCoreApplication, QObject, pyqtSignal

from core.utils.win32.bindings.kernel32 import (
    CloseHandle,
    CreateFile,
    GetDiskFreeSpaceEx,
    GetDriveType,
    GetLogicalDrives,
    get_volume_label,
    kernel32,
)
from core.utils.win32.bindings.pdh import pdh
from core.utils.win32.constants import (
    ATA_DATA_TYPE_LOG_PAGE,
    BUS_TYPE_MMC,
    BUS_TYPE_NVME,
    BUS_TYPE_SD,
    BUS_TYPE_USB,
    DRIVE_FIXED,
    DRIVE_REMOVABLE,
    FILE_SHARE_READ,
    FILE_SHARE_WRITE,
    INVALID_HANDLE_VALUE,
    IOCTL_STORAGE_GET_DEVICE_NUMBER,
    IOCTL_STORAGE_PREDICT_FAILURE,
    IOCTL_STORAGE_QUERY_PROPERTY,
    NVME_DATA_TYPE_LOG_PAGE,
    NVME_LOG_PAGE_HEALTH_INFO,
    OPEN_EXISTING,
    PDH_FMT_DOUBLE,
    PROTOCOL_TYPE_ATA,
    PROTOCOL_TYPE_NVME,
    SEM_FAILCRITICALERRORS,
    STORAGE_PROPERTY_DEVICE,
    STORAGE_PROPERTY_PROTOCOL_SPECIFIC,
    STORAGE_PROPERTY_SEEK_PENALTY,
    STORAGE_PROPERTY_TEMPERATURE,
)
from core.utils.win32.structs import (
    DEVICE_SEEK_PENALTY_DESCRIPTOR,
    PDH_FMT_COUNTERVALUE_ITEM_W,
    STORAGE_DEVICE_DESCRIPTOR,
    STORAGE_DEVICE_NUMBER,
    STORAGE_PREDICT_FAILURE,
    STORAGE_PROPERTY_QUERY,
    STORAGE_PROTOCOL_DATA_DESCRIPTOR,
    STORAGE_PROTOCOL_SPECIFIC_DATA,
    STORAGE_TEMPERATURE_DATA_DESCRIPTOR,
)

logger = logging.getLogger("disk")

SENSORS_INTERVAL_S = 60
UNKNOWN = -1
TEMPERATURE_NOT_REPORTED = -0x8000
LOG_PAGE_SIZE = 512

ATA_DEVICE_STATISTICS_LOG = 0x04
ATA_SOLID_STATE_PAGE = 0x07
# Supported and valid
ATA_STATISTIC_FLAGS = 0xC0

SMART_ATTRIBUTES_OFFSET = 2
SMART_ATTRIBUTE_SIZE = 12
SMART_ATTRIBUTE_COUNT = 30
SMART_TEMPERATURE = 194

BUS_NAMES = {BUS_TYPE_NVME: "NVMe", BUS_TYPE_USB: "USB", BUS_TYPE_SD: "SD", BUS_TYPE_MMC: "SD"}


class Sensors(NamedTuple):
    temperature: int = UNKNOWN
    temperature_limit: int = UNKNOWN
    health: int = UNKNOWN


class Disk(NamedTuple):
    model: str = ""
    type: str = ""
    sensors: Sensors = Sensors()


class Drive(NamedTuple):
    letter: str
    name: str
    removable: bool
    total: int
    used: int
    free: int
    percent: float
    read: float
    write: float
    disk: Disk = Disk()


def open_device(path: str) -> int | None:
    # No access rights: enough for queries, and needs no admin
    handle = CreateFile(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, None, OPEN_EXISTING, 0)
    return None if handle in (None, INVALID_HANDLE_VALUE) else handle


def device_io(handle: int, code: int, query: bytes, size: int) -> bytes:
    """The device's answer, or b"" when it doesn't support the query."""
    out = create_string_buffer(size)
    returned = wintypes.DWORD()
    source = create_string_buffer(query, len(query)) if query else None
    if not kernel32.DeviceIoControl(handle, code, source, len(query), out, size, byref(returned), None):
        return b""
    return out.raw[: returned.value]


def query_property(handle: int, property_id: int, size: int = 1024) -> bytes:
    return device_io(handle, IOCTL_STORAGE_QUERY_PROPERTY, bytes(STORAGE_PROPERTY_QUERY(PropertyId=property_id)), size)


def query_log(handle: int, protocol: int, data_type: int, log: int, page: int = 0) -> bytes:
    header = bytes(STORAGE_PROPERTY_QUERY(PropertyId=STORAGE_PROPERTY_PROTOCOL_SPECIFIC))
    request = STORAGE_PROTOCOL_SPECIFIC_DATA(
        ProtocolType=protocol,
        DataType=data_type,
        ProtocolDataRequestValue=log,
        ProtocolDataRequestSubValue=page,
        ProtocolDataOffset=sizeof(STORAGE_PROTOCOL_SPECIFIC_DATA),
        ProtocolDataLength=LOG_PAGE_SIZE,
    )
    query = header[: STORAGE_PROPERTY_QUERY.AdditionalParameters.offset] + bytes(request) + bytes(LOG_PAGE_SIZE)
    answer = device_io(handle, IOCTL_STORAGE_QUERY_PROPERTY, query, len(query))
    if len(answer) < sizeof(STORAGE_PROTOCOL_DATA_DESCRIPTOR):
        return b""
    data = STORAGE_PROTOCOL_DATA_DESCRIPTOR.from_buffer_copy(answer).ProtocolSpecificData
    start = STORAGE_PROTOCOL_DATA_DESCRIPTOR.ProtocolSpecificData.offset + data.ProtocolDataOffset
    return answer[start : start + data.ProtocolDataLength]


def parse_model(descriptor: bytes) -> tuple[str, int]:
    """(model, bus type)"""
    if len(descriptor) < sizeof(STORAGE_DEVICE_DESCRIPTOR):
        return "", 0
    header = STORAGE_DEVICE_DESCRIPTOR.from_buffer_copy(descriptor)
    parts = [
        descriptor[offset:].split(b"\0")[0].decode("ascii", "ignore").strip()
        for offset in (header.VendorIdOffset, header.ProductIdOffset)
        if offset
    ]
    return " ".join(part for part in parts if part), header.BusType


def parse_temperature(descriptor: bytes) -> tuple[int, int]:
    """(temperature, the temperature the disk warns at)"""
    if len(descriptor) < sizeof(STORAGE_TEMPERATURE_DATA_DESCRIPTOR):
        return UNKNOWN, UNKNOWN
    data = STORAGE_TEMPERATURE_DATA_DESCRIPTOR.from_buffer_copy(descriptor)
    if not data.InfoCount or data.TemperatureInfo[0].Temperature == TEMPERATURE_NOT_REPORTED:
        return UNKNOWN, UNKNOWN
    limit = data.WarningTemperature if data.WarningTemperature > 0 else UNKNOWN
    return data.TemperatureInfo[0].Temperature, limit


def parse_nvme_health(log: bytes) -> int:
    return max(0, 100 - log[5]) if len(log) == LOG_PAGE_SIZE else UNKNOWN


def parse_ata_health(page: bytes) -> int:
    if len(page) != LOG_PAGE_SIZE or page[2] != ATA_SOLID_STATE_PAGE:
        return UNKNOWN
    return max(0, 100 - page[8]) if page[15] & ATA_STATISTIC_FLAGS == ATA_STATISTIC_FLAGS else UNKNOWN


def parse_smart_temperature(data: bytes) -> int:
    # The bytes of a SMART table add up to 0
    if len(data) != LOG_PAGE_SIZE or sum(data) & 0xFF:
        return UNKNOWN
    for index in range(SMART_ATTRIBUTE_COUNT):
        start = SMART_ATTRIBUTES_OFFSET + index * SMART_ATTRIBUTE_SIZE
        if data[start] == SMART_TEMPERATURE:
            return data[start + 5] or UNKNOWN
    return UNKNOWN


def disk_type(handle: int, bus: int) -> str:
    if bus in BUS_NAMES:
        return BUS_NAMES[bus]
    answer = query_property(handle, STORAGE_PROPERTY_SEEK_PENALTY)
    if len(answer) < DEVICE_SEEK_PENALTY_DESCRIPTOR.IncursSeekPenalty.offset + 1:
        return ""
    return "HDD" if answer[DEVICE_SEEK_PENALTY_DESCRIPTOR.IncursSeekPenalty.offset] else "SSD"


def read_sensors(handle: int, bus: int) -> Sensors:
    temperature, limit = parse_temperature(query_property(handle, STORAGE_PROPERTY_TEMPERATURE))
    if bus == BUS_TYPE_NVME:
        health = parse_nvme_health(
            query_log(handle, PROTOCOL_TYPE_NVME, NVME_DATA_TYPE_LOG_PAGE, NVME_LOG_PAGE_HEALTH_INFO)
        )
    else:
        if temperature == UNKNOWN:
            answer = device_io(handle, IOCTL_STORAGE_PREDICT_FAILURE, b"", sizeof(STORAGE_PREDICT_FAILURE))
            temperature = parse_smart_temperature(answer[STORAGE_PREDICT_FAILURE.VendorSpecific.offset :])
        health = parse_ata_health(
            query_log(
                handle, PROTOCOL_TYPE_ATA, ATA_DATA_TYPE_LOG_PAGE, ATA_DEVICE_STATISTICS_LOG, ATA_SOLID_STATE_PAGE
            )
        )
    return Sensors(temperature, limit, health)


def is_spinning(handle: int) -> bool:
    on = wintypes.BOOL(True)
    return not kernel32.GetDevicePowerState(handle, byref(on)) or bool(on.value)


def disk_number(letter: str) -> int | None:
    handle = open_device(rf"\\.\{letter}:")
    if handle is None:
        return None
    try:
        answer = device_io(handle, IOCTL_STORAGE_GET_DEVICE_NUMBER, b"", sizeof(STORAGE_DEVICE_NUMBER))
    finally:
        CloseHandle(handle)
    if len(answer) < sizeof(STORAGE_DEVICE_NUMBER):
        return None
    return STORAGE_DEVICE_NUMBER.from_buffer_copy(answer).DeviceNumber


class DriveSpeeds:
    def __init__(self) -> None:
        self._query = wintypes.HANDLE()
        self._reads = wintypes.HANDLE()
        self._writes = wintypes.HANDLE()
        if pdh.PdhOpenQueryW(None, None, byref(self._query)) != 0:
            logger.warning("Cannot read disk speeds: PdhOpenQuery failed")
            return
        pdh.PdhAddEnglishCounterW(self._query, r"\LogicalDisk(*)\Disk Read Bytes/sec", None, byref(self._reads))
        pdh.PdhAddEnglishCounterW(self._query, r"\LogicalDisk(*)\Disk Write Bytes/sec", None, byref(self._writes))

    def read(self) -> tuple[dict[str, float], dict[str, float]]:
        """Bytes per second since the last call, by drive letter: (read, written)."""
        if not self._query.value or pdh.PdhCollectQueryData(self._query) != 0:
            return {}, {}
        return self._values(self._reads), self._values(self._writes)

    def _values(self, counter: wintypes.HANDLE) -> dict[str, float]:
        size, count = wintypes.DWORD(0), wintypes.DWORD(0)
        pdh.PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE, byref(size), byref(count), None)
        if not size.value:
            return {}
        buffer = (c_byte * size.value)()
        if pdh.PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE, byref(size), byref(count), buffer) != 0:
            return {}
        items = ctypes.cast(buffer, ctypes.POINTER(PDH_FMT_COUNTERVALUE_ITEM_W))
        return {
            (items[i].szName or "").upper().rstrip(":"): items[i].FmtValue.doubleValue
            for i in range(count.value)
            if items[i].FmtValue.CStatus == 0
        }

    def close(self) -> None:
        if self._query.value:
            pdh.PdhCloseQuery(self._query)
            self._query = wintypes.HANDLE()


class DiskReader:
    def __init__(self) -> None:
        self._speeds = DriveSpeeds()
        # (disk number, model): (when it was read, sensors)
        self._sensors: dict[tuple[int, str], tuple[float, Sensors]] = {}

    def read(self) -> list[Drive]:
        reads, writes = self._speeds.read()
        disks: dict[int, Disk] = {}
        drives: list[Drive] = []
        present = GetLogicalDrives()
        for index, letter in enumerate(ascii_uppercase):
            if not present & 1 << index:
                continue
            root = f"{letter}:\\"
            kind = GetDriveType(root)
            if kind not in (DRIVE_FIXED, DRIVE_REMOVABLE):
                continue
            space = GetDiskFreeSpaceEx(root)
            if space is None or not space[1]:
                continue
            free, total, _ = space
            number = disk_number(letter)
            if number is not None and number not in disks:
                disks[number] = self._read_disk(number)
            drives.append(
                Drive(
                    letter=letter,
                    name=get_volume_label(root) or "",
                    removable=kind == DRIVE_REMOVABLE,
                    total=total,
                    used=total - free,
                    free=free,
                    percent=round((total - free) / total * 100, 1),
                    read=reads.get(letter, 0.0),
                    write=writes.get(letter, 0.0),
                    disk=disks[number] if number is not None else Disk(),
                )
            )
        return drives

    def _read_disk(self, number: int) -> Disk:
        handle = open_device(rf"\\.\PhysicalDrive{number}")
        if handle is None:
            return Disk()
        try:
            model, bus = parse_model(query_property(handle, STORAGE_PROPERTY_DEVICE))
            key = number, model
            read_at, sensors = self._sensors.get(key, (-SENSORS_INTERVAL_S, Sensors()))
            if monotonic() - read_at >= SENSORS_INTERVAL_S and is_spinning(handle):
                sensors = read_sensors(handle, bus)
                self._sensors[key] = monotonic(), sensors
            return Disk(model, disk_type(handle, bus), sensors)
        finally:
            CloseHandle(handle)

    def close(self) -> None:
        self._speeds.close()


class DiskWorker(QObject):
    _instance: DiskWorker | None = None
    data_ready = pyqtSignal(object)

    @classmethod
    def get_instance(cls, update_interval: int) -> DiskWorker:
        if cls._instance is None:
            cls._instance = cls(update_interval)
            cls._instance._thread.start()
        cls._instance._users += 1
        return cls._instance

    def release(self) -> None:
        self._users -= 1
        if not self._users:
            # Not waited for: a slow disk must not hold up the bar
            DiskWorker._instance = None
            self._stop_event.set()

    def __init__(self, update_interval: int, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._users = 0
        self._update_interval = update_interval
        self._stop_event = threading.Event()
        self._thread = threading.Thread(target=self._run, name="DiskWorker", daemon=True)
        self.last: list[Drive] | None = None
        app = QCoreApplication.instance()
        if app is not None:
            app.aboutToQuit.connect(self.stop)

    def set_update_interval(self, update_interval: int) -> None:
        self._update_interval = update_interval

    def stop(self) -> None:
        self._stop_event.set()
        self._thread.join(2)
        DiskWorker._instance = None

    def _run(self) -> None:
        # No "insert a disk" message from Windows for an empty card reader
        kernel32.SetThreadErrorMode(SEM_FAILCRITICALERRORS, None)
        reader = DiskReader()
        try:
            while not self._stop_event.is_set():
                try:
                    drives = self.last = reader.read()
                    if not self._stop_event.is_set():
                        self.data_ready.emit(drives)
                except Exception:
                    logger.exception("Reading the disks failed")
                self._stop_event.wait(self._update_interval / 1000)
        finally:
            reader.close()
