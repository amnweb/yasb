import logging
import re
from collections.abc import Callable
from ctypes import Array, addressof, byref, c_char, c_void_p, create_string_buffer, sizeof, wstring_at
from ctypes.wintypes import DWORD, HANDLE
from dataclasses import dataclass, field

from core.services.logitech.hidpp import (
    LOGITECH_VENDOR_ID,
    LONG_LENGTH,
    SHORT_LENGTH,
    USAGE_PAGE_BLUETOOTH,
    USAGE_PAGE_RECEIVER,
)
from core.utils.win32.bindings.cfgmgr32 import PCM_NOTIFY_CALLBACK, cfgmgr32
from core.utils.win32.bindings.hid import hid
from core.utils.win32.bindings.kernel32 import (
    CancelIoEx,
    CloseHandle,
    CreateEvent,
    GetLastError,
    GetOverlappedResult,
    ReadFileOverlapped,
    WaitForSingleObject,
    kernel32,
)
from core.utils.win32.bindings.setupapi import setupapi
from core.utils.win32.constants import (
    CM_NOTIFY_ACTION_DEVICEINTERFACEARRIVAL,
    CM_NOTIFY_FILTER_TYPE_DEVICEINTERFACE,
    CR_SUCCESS,
    DIGCF_DEVICEINTERFACE,
    DIGCF_PRESENT,
    ERROR_IO_PENDING,
    FILE_FLAG_OVERLAPPED,
    FILE_SHARE_READ,
    FILE_SHARE_WRITE,
    GENERIC_READ,
    GENERIC_WRITE,
    HIDP_STATUS_SUCCESS,
    INVALID_HANDLE_VALUE,
    OPEN_EXISTING,
    WAIT_OBJECT_0,
)
from core.utils.win32.structs import (
    CM_NOTIFY_FILTER,
    GUID,
    HIDD_ATTRIBUTES,
    HIDP_CAPS,
    OVERLAPPED,
    SP_DEVICE_INTERFACE_DATA,
)

logger = logging.getLogger("logitech")

WRITE_TIMEOUT_MS = 1000


@dataclass(frozen=True)
class CollectionInfo:
    path: str
    usage_page: int
    input_length: int
    output_length: int

    @property
    def group(self) -> str:
        """The path without its collection and instance number."""
        path = re.sub(r"&col[0-9a-f]+", "", self.path.lower())
        return re.sub(r"&[0-9a-f]{4}(#\{)", r"\1", path)


def hid_guid() -> GUID:
    guid = GUID()
    hid.HidD_GetHidGuid(byref(guid))
    return guid


def _interface_paths(guid: GUID) -> list[str]:
    info = setupapi.SetupDiGetClassDevsW(byref(guid), None, None, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE)
    if info == INVALID_HANDLE_VALUE:
        return []
    paths: list[str] = []
    try:
        index = 0
        while True:
            data = SP_DEVICE_INTERFACE_DATA()
            data.cbSize = sizeof(SP_DEVICE_INTERFACE_DATA)
            if not setupapi.SetupDiEnumDeviceInterfaces(info, None, byref(guid), index, byref(data)):
                break
            index += 1
            size = DWORD(0)
            setupapi.SetupDiGetDeviceInterfaceDetailW(info, byref(data), None, 0, byref(size), None)
            if not size.value:
                continue
            buffer = create_string_buffer(size.value)
            # Size of the fixed part: 8 on x64, 6 on x86
            DWORD.from_buffer(buffer).value = 8 if sizeof(c_void_p) == 8 else 6
            if setupapi.SetupDiGetDeviceInterfaceDetailW(info, byref(data), buffer, size.value, None, None):
                # DevicePath follows cbSize
                paths.append(wstring_at(addressof(buffer) + sizeof(DWORD)))
    finally:
        setupapi.SetupDiDestroyDeviceInfoList(info)
    return paths


def _describe(path: str) -> CollectionInfo | None:
    # No access is needed for attributes and capabilities
    handle = kernel32.CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, None, OPEN_EXISTING, 0, None)
    if handle == INVALID_HANDLE_VALUE:
        return None
    try:
        attributes = HIDD_ATTRIBUTES()
        attributes.Size = sizeof(HIDD_ATTRIBUTES)
        if not hid.HidD_GetAttributes(handle, byref(attributes)) or attributes.VendorID != LOGITECH_VENDOR_ID:
            return None
        preparsed = c_void_p()
        if not hid.HidD_GetPreparsedData(handle, byref(preparsed)):
            return None
        try:
            caps = HIDP_CAPS()
            if hid.HidP_GetCaps(preparsed, byref(caps)) != HIDP_STATUS_SUCCESS:
                return None
        finally:
            hid.HidD_FreePreparsedData(preparsed)
    finally:
        CloseHandle(handle)
    if caps.UsagePage not in (USAGE_PAGE_RECEIVER, USAGE_PAGE_BLUETOOTH):
        return None
    if caps.OutputReportByteLength not in (SHORT_LENGTH, LONG_LENGTH):
        return None
    return CollectionInfo(path, caps.UsagePage, caps.InputReportByteLength, caps.OutputReportByteLength)


def find_collections() -> list[CollectionInfo]:
    found: list[CollectionInfo] = []
    for path in _interface_paths(hid_guid()):
        # vid_046d for receivers, 046d_pid for Bluetooth
        if "046d" not in path.lower():
            continue
        if (info := _describe(path)) is not None:
            found.append(info)
    return found


@dataclass(eq=False)
class Collection:
    info: CollectionInfo
    handle: int
    event: int
    write_event: int
    buffer: Array[c_char]
    overlapped: OVERLAPPED = field(default_factory=OVERLAPPED)
    # A read Windows refused at once never completes
    pending: bool = False

    @classmethod
    def open(cls, info: CollectionInfo) -> Collection | None:
        handle = kernel32.CreateFileW(
            info.path,
            GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            None,
            OPEN_EXISTING,
            FILE_FLAG_OVERLAPPED,
            None,
        )
        if handle == INVALID_HANDLE_VALUE:
            return None
        collection = cls(
            info,
            handle,
            CreateEvent(None, True, False, None),
            CreateEvent(None, True, False, None),
            create_string_buffer(max(info.input_length, LONG_LENGTH)),
        )
        if not collection.start_read():
            collection.close()
            return None
        return collection

    def start_read(self) -> bool:
        self.overlapped = OVERLAPPED(hEvent=self.event)
        self.pending = (
            ReadFileOverlapped(self.handle, self.buffer, byref(self.overlapped)) or GetLastError() == ERROR_IO_PENDING
        )
        return self.pending

    def finish_read(self) -> bytes | None:
        ok, size = GetOverlappedResult(self.handle, byref(self.overlapped), False)
        self.pending = False
        if not ok:
            return None
        return self.buffer.raw[:size]

    def write(self, report: bytes) -> bool:
        # Windows takes exactly the collection's output report length
        buffer = create_string_buffer(report[: self.info.output_length], self.info.output_length)
        overlapped = OVERLAPPED(hEvent=self.write_event)
        if not kernel32.WriteFile(self.handle, buffer, self.info.output_length, None, byref(overlapped)):
            if GetLastError() != ERROR_IO_PENDING:
                return False
            if WaitForSingleObject(self.write_event, WRITE_TIMEOUT_MS) != WAIT_OBJECT_0:
                CancelIoEx(self.handle, byref(overlapped))
                GetOverlappedResult(self.handle, byref(overlapped), True)
                return False
        ok, _ = GetOverlappedResult(self.handle, byref(overlapped), False)
        return ok

    def close(self) -> None:
        # Windows may write into the buffer until the cancel is done
        if self.pending:
            CancelIoEx(self.handle, byref(self.overlapped))
            GetOverlappedResult(self.handle, byref(self.overlapped), True)
            self.pending = False
        CloseHandle(self.handle)
        CloseHandle(self.event)
        CloseHandle(self.write_event)


class HidArrivals:
    """Calls on_arrival from a Windows thread pool thread."""

    def __init__(self, on_arrival: Callable[[], None]) -> None:
        self._on_arrival = on_arrival
        self._callback = PCM_NOTIFY_CALLBACK(self._notify)
        self._handle = HANDLE()
        notify_filter = CM_NOTIFY_FILTER()
        notify_filter.cbSize = sizeof(CM_NOTIFY_FILTER)
        notify_filter.FilterType = CM_NOTIFY_FILTER_TYPE_DEVICEINTERFACE
        notify_filter.u.ClassGuid = hid_guid()
        result = cfgmgr32.CM_Register_Notification(byref(notify_filter), None, self._callback, byref(self._handle))
        if result != CR_SUCCESS:
            logger.warning("Cannot watch for new HID devices: CONFIGRET %d", result)
            self._handle = HANDLE()

    def _notify(self, _notification: int, _context: int, action: int, _data: int, _size: int) -> int:
        if action == CM_NOTIFY_ACTION_DEVICEINTERFACEARRIVAL:
            try:
                self._on_arrival()
            except Exception:
                logger.exception("HID arrival callback failed")
        return 0

    def close(self) -> None:
        if self._handle.value:
            cfgmgr32.CM_Unregister_Notification(self._handle)
            self._handle = HANDLE()
