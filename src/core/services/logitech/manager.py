import logging
import threading
import time
from collections import deque
from collections.abc import Callable
from ctypes.wintypes import HANDLE
from dataclasses import dataclass, field, replace
from queue import Empty, SimpleQueue
from typing import Any, ClassVar

from PyQt6.QtCore import QCoreApplication, QObject, pyqtSignal

from core.services.logitech import hidpp
from core.services.logitech.hid_io import Collection, CollectionInfo, HidArrivals, find_collections
from core.services.logitech.hidpp import Battery
from core.utils.win32.bindings.kernel32 import CloseHandle, CreateEvent, ResetEvent, SetEvent, WaitForMultipleObjects
from core.utils.win32.constants import INFINITE, WAIT_OBJECT_0, WAIT_TIMEOUT

logger = logging.getLogger("logitech")

# A sleeping device can take over a second to answer
REQUEST_TIMEOUT = 2.0
REGISTER_TIMEOUT = 1.0
# Windows adds a device's collections one by one
ARRIVAL_SETTLE = 0.5
# WaitForMultipleObjects takes at most 64 handles, one of them the wake event
MAX_COLLECTIONS = 63


@dataclass(eq=False)
class Endpoint:
    key: str
    usage_page: int
    collections: list[Collection] = field(default_factory=list[Collection])
    # "receiver", "bluetooth" or "usb"
    connection: str = ""

    def collection(self, length: int) -> Collection | None:
        return next((c for c in self.collections if c.info.output_length == length), None)


@dataclass
class DeviceState:
    endpoint: str
    index: int
    connection: str
    name: str
    kind: str
    battery_feature: int
    battery_index: int
    battery: Battery
    # The device measures an exact percentage
    gauge: bool = True
    # The same over every connection
    unit: str = ""
    online: bool = True

    @property
    def id(self) -> str:
        return f"{self.endpoint}#{self.index}"

    def same_device(self, other: DeviceState) -> bool:
        return self.unit == other.unit if self.unit and other.unit else self.name == other.name

    def row(self) -> dict[str, Any]:
        return {
            "id": self.id,
            "name": self.name,
            "kind": self.kind,
            "connection": self.connection,
            "online": self.online,
            "percent": self.battery.percent,
            "level": self.battery.level,
            "charging": self.battery.charging,
            "full": self.battery.full,
            "voltage": self.battery.voltage,
            "source": self.battery.source,
        }


class LogitechManager(QObject):
    devices_changed = pyqtSignal(object)  # list[dict[str, Any]]
    refresh_finished = pyqtSignal()

    _instance: ClassVar[LogitechManager | None] = None
    _users: ClassVar[int] = 0

    def __init__(self) -> None:
        super().__init__()
        self._endpoints: dict[str, Endpoint] = {}
        self._devices: dict[tuple[str, int], DeviceState] = {}
        self._no_battery: set[tuple[str, int]] = set()
        self._tasks: deque[tuple[str, str, int]] = deque()
        self._commands: SimpleQueue[str] = SimpleQueue()
        self._wake = CreateEvent(None, False, False, None)
        self._rescan_at: float | None = time.monotonic()
        self._sw_id = 0
        self._stopping = False
        self._rows: list[dict[str, Any]] = []
        self._refreshing = False
        self._thread = threading.Thread(target=self._run, name="LogitechManager", daemon=True)

    @classmethod
    def acquire(cls) -> LogitechManager:
        if cls._instance is None:
            cls._instance = cls()
            cls._instance.start()
        cls._users += 1
        return cls._instance

    def release(self) -> None:
        type(self)._users = max(type(self)._users - 1, 0)
        if type(self)._users > 0:
            return
        type(self)._instance = None
        self.stop()

    @property
    def rows(self) -> list[dict[str, Any]]:
        return list(self._rows)

    def refresh(self) -> None:
        self._command("refresh")

    def start(self) -> None:
        self._thread.start()
        app = QCoreApplication.instance()
        if app is not None:
            app.aboutToQuit.connect(self.stop)

    def stop(self) -> None:
        if self._stopping:
            return
        self._stopping = True
        if self._thread.ident is None:
            # Never started
            CloseHandle(self._wake)
            return
        SetEvent(self._wake)
        self._thread.join(3)

    def _command(self, command: str) -> None:
        self._commands.put(command)
        SetEvent(self._wake)

    def _run(self) -> None:
        arrivals = HidArrivals(lambda: self._command("rescan"))
        try:
            while not self._stopping:
                self._take_commands()
                self._finish_refresh()
                if self._rescan_at is not None and time.monotonic() >= self._rescan_at:
                    self._rescan_at = None
                    self._rescan()
                if self._tasks:
                    self._run_task(*self._tasks.popleft())
                    continue
                timeout = INFINITE
                if self._rescan_at is not None:
                    timeout = max(int((self._rescan_at - time.monotonic()) * 1000), 0)
                if (received := self._wait(timeout)) is not None:
                    self._on_report(*received)
        except Exception:
            logger.exception("The Logitech thread stopped")
        finally:
            arrivals.close()
            for endpoint in list(self._endpoints.values()):
                for collection in endpoint.collections:
                    collection.close()
            self._endpoints.clear()
            CloseHandle(self._wake)

    def _take_commands(self) -> None:
        while True:
            try:
                command = self._commands.get_nowait()
            except Empty:
                return
            if command == "rescan":
                self._rescan_at = time.monotonic() + ARRIVAL_SETTLE
            elif command == "refresh":
                self._refreshing = True
                for device in self._devices.values():
                    if device.online:
                        self._schedule("battery", device.endpoint, device.index)

    def _finish_refresh(self) -> None:
        if self._refreshing and not any(task[0] == "battery" for task in self._tasks):
            self._refreshing = False
            self.refresh_finished.emit()

    def _schedule(self, task: str, endpoint: str, index: int) -> None:
        # A probe also reads the battery
        item = (task, endpoint, index)
        if item in self._tasks or ("probe", endpoint, index) in self._tasks:
            return
        self._tasks.append(item)

    def _wait(self, timeout_ms: int) -> tuple[Endpoint, bytes] | None:
        collections = [(endpoint, c) for endpoint in self._endpoints.values() for c in endpoint.collections]
        collections = collections[:MAX_COLLECTIONS]
        handles = (HANDLE * (len(collections) + 1))(self._wake, *(c.event for _, c in collections))
        result = WaitForMultipleObjects(len(handles), handles, False, timeout_ms)
        if result == WAIT_TIMEOUT or result == WAIT_OBJECT_0:
            return None
        position = result - WAIT_OBJECT_0 - 1
        if not 0 <= position < len(collections):
            # WAIT_FAILED
            time.sleep(0.1)
            return None
        endpoint, collection = collections[position]
        ResetEvent(collection.event)
        report = collection.finish_read()
        if report is None or not collection.start_read():
            self._lose(endpoint, collection)
            return None
        return endpoint, report

    def _lose(self, endpoint: Endpoint, collection: Collection) -> None:
        collection.close()
        endpoint.collections.remove(collection)
        if endpoint.collections:
            return
        del self._endpoints[endpoint.key]
        self._tasks = deque(task for task in self._tasks if task[1] != endpoint.key)
        self._set_offline(lambda device: device.endpoint == endpoint.key)

    def _rescan(self) -> None:
        groups: dict[str, list[CollectionInfo]] = {}
        for info in find_collections():
            groups.setdefault(info.group, []).append(info)
        for key, infos in groups.items():
            endpoint = self._endpoints.get(key)
            new = endpoint is None
            if endpoint is None:
                endpoint = Endpoint(key, infos[0].usage_page)
            opened = {c.info.path for c in endpoint.collections}
            for info in infos:
                if info.path in opened or sum(len(e.collections) for e in self._endpoints.values()) >= MAX_COLLECTIONS:
                    continue
                if (collection := Collection.open(info)) is not None:
                    endpoint.collections.append(collection)
            if new and endpoint.collection(hidpp.LONG_LENGTH) is not None:
                self._endpoints[key] = endpoint
                self._start(endpoint)
            elif new:
                for collection in endpoint.collections:
                    collection.close()

    def _start(self, endpoint: Endpoint) -> None:
        if endpoint.usage_page == hidpp.USAGE_PAGE_BLUETOOTH:
            endpoint.connection = "bluetooth"
            self._schedule("probe", endpoint.key, hidpp.RECEIVER_INDEX)
            return
        # Only a USB device answers HID++ 2.0 at the receiver's index
        if self._request(endpoint, hidpp.RECEIVER_INDEX, hidpp.ROOT, 0, *_feature_bytes(hidpp.DEVICE_NAME)):
            endpoint.connection = "usb"
            self._schedule("probe", endpoint.key, hidpp.RECEIVER_INDEX)
            return
        endpoint.connection = "receiver"
        flags = self._register(endpoint, hidpp.GET_REGISTER, hidpp.REGISTER_NOTIFICATIONS)
        if flags is not None:
            value = (flags[0] << 16) | (flags[1] << 8) | flags[2]
            if not value & hidpp.NOTIFY_WIRELESS:
                value |= hidpp.NOTIFY_WIRELESS
                self._register(endpoint, hidpp.SET_REGISTER, hidpp.REGISTER_NOTIFICATIONS, *value.to_bytes(3, "big"))
        # Each paired device then announces itself
        if (
            self._register(endpoint, hidpp.SET_REGISTER, hidpp.REGISTER_CONNECTION_STATE, hidpp.ANNOUNCE_DEVICES)
            is None
        ):
            for index in hidpp.PAIRED_INDICES:
                self._schedule("probe", endpoint.key, index)

    def _run_task(self, task: str, key: str, index: int) -> None:
        endpoint = self._endpoints.get(key)
        if endpoint is None:
            return
        if task == "probe":
            self._probe(endpoint, index)
        elif task == "battery" and (device := self._devices.get((key, index))) is not None:
            function = hidpp.battery_request_function(device.battery_feature)
            params = self._request(endpoint, index, device.battery_index, function)
            battery = hidpp.parse_battery(device.battery_feature, params, device.gauge) if params else None
            if battery is not None:
                self._update(device, battery=battery, online=True)

    def _probe(self, endpoint: Endpoint, index: int) -> None:
        battery_feature = battery_index = 0
        for feature in hidpp.BATTERY_FEATURES:
            reply = self._request(endpoint, index, hidpp.ROOT, 0, *_feature_bytes(feature))
            if reply is None:
                # Empty slot, or the device is asleep
                return
            if reply[0]:
                battery_feature, battery_index = feature, reply[0]
                break
        if not battery_index:
            self._no_battery.add((endpoint.key, index))
            return
        gauge = self._gauge(endpoint, index, battery_feature, battery_index)
        params = self._request(endpoint, index, battery_index, hidpp.battery_request_function(battery_feature))
        battery = hidpp.parse_battery(battery_feature, params, gauge) if params else None
        if battery is None:
            known = self._devices.get((endpoint.key, index))
            battery = known.battery if known is not None else Battery()
        unit = self._unit(endpoint, index)
        name, kind = self._name_and_kind(endpoint, index)
        device = DeviceState(
            endpoint.key, index, endpoint.connection, name, kind, battery_feature, battery_index, battery, gauge, unit
        )
        for key, other in list(self._devices.items()):
            if key != (endpoint.key, index) and not other.online and other.same_device(device):
                del self._devices[key]
        self._devices[(endpoint.key, index)] = device
        self._publish()

    def _gauge(self, endpoint: Endpoint, index: int, feature: int, feature_index: int) -> bool:
        function = hidpp.capability_request_function(feature)
        if function is None:
            return True
        reply = self._request(endpoint, index, feature_index, function)
        return hidpp.has_gauge(feature, reply) if reply else True

    def _unit(self, endpoint: Endpoint, index: int) -> str:
        reply = self._request(endpoint, index, hidpp.ROOT, 0, *_feature_bytes(hidpp.DEVICE_INFO))
        if not reply or not reply[0]:
            return ""
        info = self._request(endpoint, index, reply[0], 0)
        if not info or not any(info[1:5]):
            return ""
        return info[1:5].hex()

    def _name_and_kind(self, endpoint: Endpoint, index: int) -> tuple[str, str]:
        reply = self._request(endpoint, index, hidpp.ROOT, 0, *_feature_bytes(hidpp.DEVICE_NAME))
        if not reply or not reply[0]:
            return "Logitech device", ""
        feature_index = reply[0]
        count = self._request(endpoint, index, feature_index, 0)
        name = b""
        while count and len(name) < count[0]:
            chunk = self._request(endpoint, index, feature_index, 1, len(name))
            if not chunk:
                break
            name += chunk[: count[0] - len(name)]
        kind_reply = self._request(endpoint, index, feature_index, 2)
        kind = hidpp.DEVICE_KINDS.get(kind_reply[0], "") if kind_reply else ""
        return name.decode("utf-8", "replace").strip("\0 ") or "Logitech device", kind

    def _on_report(self, endpoint: Endpoint, report: bytes) -> None:
        if (change := hidpp.connection_change(report)) is not None:
            index, linked = change
            if linked:
                self._schedule("probe", endpoint.key, index)
            else:
                self._set_offline(lambda device: device.endpoint == endpoint.key and device.index == index)
            return
        if (event := hidpp.notification_feature(report)) is None:
            return
        index, feature_index, event_id = event
        if endpoint.connection == "receiver" and index == hidpp.RECEIVER_INDEX:
            # The receiver's own, such as pairing
            return
        device = self._devices.get((endpoint.key, index))
        if device is None:
            if (endpoint.key, index) in self._no_battery:
                return
            # Asleep at start, awake now
            self._schedule("probe", endpoint.key, index)
            return
        if feature_index == device.battery_index and event_id == 0:
            battery = hidpp.parse_battery(device.battery_feature, report[4:], device.gauge)
            if battery is not None:
                self._update(device, battery=battery, online=True)

    def _update(self, device: DeviceState, **changes: Any) -> None:
        updated = replace(device, **changes)
        if updated != device:
            self._devices[(device.endpoint, device.index)] = updated
            self._publish()

    def _set_offline(self, which: Callable[[DeviceState], bool]) -> None:
        for key, device in list(self._devices.items()):
            if not which(device) or not device.online:
                continue
            if any(
                other.online and other.same_device(device) for other in self._devices.values() if other is not device
            ):
                # Online another way
                del self._devices[key]
                self._publish()
            else:
                self._update(device, online=False)

    def _publish(self) -> None:
        rows = [device.row() for device in self._devices.values()]
        rows.sort(key=lambda row: (not row["online"], row["name"].lower()))
        self._rows = rows
        self.devices_changed.emit(list(rows))

    def _next_sw_id(self) -> int:
        self._sw_id = self._sw_id % 15 + 1
        return self._sw_id

    def _await(self, endpoint: Endpoint, match: Callable[[bytes], bool], timeout: float) -> bytes | None:
        deadline = time.monotonic() + timeout
        while not self._stopping and endpoint.key in self._endpoints:
            left = deadline - time.monotonic()
            if left <= 0:
                return None
            received = self._wait(int(left * 1000) + 1)
            if received is None:
                continue
            source, report = received
            if source is endpoint and match(report):
                return report
            self._on_report(source, report)
        return None

    def _request(self, endpoint: Endpoint, index: int, feature_index: int, function: int, *params: int) -> bytes | None:
        collection = endpoint.collection(hidpp.LONG_LENGTH)
        if collection is None:
            return None
        sw_id = self._next_sw_id()
        if not collection.write(hidpp.long_request(index, feature_index, function, sw_id, *params)):
            return None
        report = self._await(
            endpoint,
            lambda r: (
                hidpp.is_reply(r, index, feature_index, function, sw_id)
                or hidpp.is_error(r, index, feature_index, function, sw_id)
            ),
            REQUEST_TIMEOUT,
        )
        if report is None or not hidpp.is_reply(report, index, feature_index, function, sw_id):
            return None
        return report[4:]

    def _register(self, endpoint: Endpoint, sub_id: int, register: int, *params: int) -> bytes | None:
        collection = endpoint.collection(hidpp.SHORT_LENGTH)
        if collection is None:
            return None
        if not collection.write(hidpp.short_register(hidpp.RECEIVER_INDEX, sub_id, register, *params)):
            return None
        report = self._await(
            endpoint,
            lambda r: hidpp.is_register_reply(r, sub_id, register) or hidpp.is_register_error(r, sub_id, register),
            REGISTER_TIMEOUT,
        )
        if report is None or not hidpp.is_register_reply(report, sub_id, register):
            return None
        return report[4:]


def _feature_bytes(feature: int) -> tuple[int, int]:
    return feature >> 8, feature & 0xFF
