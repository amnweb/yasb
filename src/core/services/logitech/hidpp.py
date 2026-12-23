from bisect import bisect_left
from dataclasses import dataclass

LOGITECH_VENDOR_ID = 0x046D

SHORT_REPORT = 0x10
LONG_REPORT = 0x11
SHORT_LENGTH = 7
LONG_LENGTH = 20

# Receivers and USB devices, then Bluetooth
USAGE_PAGE_RECEIVER = 0xFF00
USAGE_PAGE_BLUETOOTH = 0xFF43

# The receiver itself, or a Bluetooth or USB device
RECEIVER_INDEX = 0xFF
PAIRED_INDICES = range(1, 7)

# HID++ 1.0 sub ids
SET_REGISTER = 0x80
GET_REGISTER = 0x81
ERROR_1_0 = 0x8F
DEVICE_CONNECTION = 0x41
# HID++ 2.0 error, in the feature index's place
ERROR_2_0 = 0xFF

# Receiver registers
REGISTER_NOTIFICATIONS = 0x00
REGISTER_CONNECTION_STATE = 0x02
# Device connections and disconnections
NOTIFY_WIRELESS = 0x000100
# Each paired device announces itself again
ANNOUNCE_DEVICES = 0x02

# Features
ROOT = 0x0000
DEVICE_INFO = 0x0003
DEVICE_NAME = 0x0005
BATTERY_STATUS = 0x1000
BATTERY_VOLTAGE = 0x1001
UNIFIED_BATTERY = 0x1004
BATTERY_FEATURES = (UNIFIED_BATTERY, BATTERY_STATUS, BATTERY_VOLTAGE)

# Requests use 1 to 15
NOTIFICATION_SW_ID = 0

# DEVICE_NAME.getDeviceType
DEVICE_KINDS = {
    0: "keyboard",
    1: "remote",
    2: "numpad",
    3: "mouse",
    4: "touchpad",
    5: "trackball",
    6: "presenter",
    7: "receiver",
    8: "headset",
    9: "webcam",
    10: "steering wheel",
    11: "joystick",
    12: "gamepad",
    13: "dock",
    14: "speaker",
    15: "microphone",
}

# mV and percent of a LiPo cell, from Solaar
VOLTAGE_CURVE = (
    (4186, 100),
    (4067, 90),
    (3989, 80),
    (3922, 70),
    (3859, 60),
    (3811, 50),
    (3778, 40),
    (3751, 30),
    (3717, 20),
    (3671, 10),
    (3646, 5),
    (3579, 2),
    (3500, 0),
)


@dataclass(frozen=True)
class Battery:
    # -1 with only a level, or while it can't measure
    percent: int = -1
    # "critical", "low", "good" or "full"
    level: str = ""
    charging: bool = False
    # Fully charged while on power
    full: bool = False
    # mV, or -1
    voltage: int = -1
    # "percent", "steps", "voltage" or "level"
    source: str = ""


def long_request(index: int, feature_index: int, function: int, sw_id: int, *params: int) -> bytes:
    return bytes([LONG_REPORT, index, feature_index, (function << 4) | sw_id, *params]).ljust(LONG_LENGTH, b"\0")


def short_register(index: int, sub_id: int, register: int, *params: int) -> bytes:
    return bytes([SHORT_REPORT, index, sub_id, register, *params]).ljust(SHORT_LENGTH, b"\0")


def is_reply(report: bytes, index: int, feature_index: int, function: int, sw_id: int) -> bool:
    return (
        len(report) >= 4
        and report[0] == LONG_REPORT
        and report[1] == index
        and report[2] == feature_index
        and report[3] == (function << 4) | sw_id
    )


def is_error(report: bytes, index: int, feature_index: int, function: int, sw_id: int) -> bool:
    if len(report) < 5 or report[1] != index:
        return False
    if report[2] == ERROR_2_0:
        return report[3] == feature_index and report[4] == (function << 4) | sw_id
    return (
        report[0] == SHORT_REPORT
        and report[2] == ERROR_1_0
        and report[3] == feature_index
        and report[4] == (function << 4) | sw_id
    )


def is_register_reply(report: bytes, sub_id: int, register: int) -> bool:
    return len(report) >= 4 and report[1] == RECEIVER_INDEX and report[2] == sub_id and report[3] == register


def is_register_error(report: bytes, sub_id: int, register: int) -> bool:
    return (
        len(report) >= 5
        and report[1] == RECEIVER_INDEX
        and report[2] == ERROR_1_0
        and report[3] == sub_id
        and report[4] == register
    )


def connection_change(report: bytes) -> tuple[int, bool] | None:
    # Short from Unifying receivers, long from Bolt
    if len(report) < SHORT_LENGTH or report[0] not in (SHORT_REPORT, LONG_REPORT) or report[2] != DEVICE_CONNECTION:
        return None
    if report[1] not in PAIRED_INDICES:
        return None
    # Bit 6 is set while the link is down
    return report[1], not report[4] & 0x40


def notification_feature(report: bytes) -> tuple[int, int, int] | None:
    if len(report) < 4 or report[0] != LONG_REPORT or report[2] in (ROOT, ERROR_2_0):
        return None
    if report[3] & 0x0F != NOTIFICATION_SW_ID:
        return None
    return report[1], report[2], report[3] >> 4


def voltage_percent(millivolts: int) -> int:
    if millivolts >= VOLTAGE_CURVE[0][0]:
        return 100
    if millivolts <= VOLTAGE_CURVE[-1][0]:
        return 0
    rising = list(reversed(VOLTAGE_CURVE))
    i = bisect_left([mv for mv, _ in rising], millivolts)
    (low_mv, low_pc), (high_mv, high_pc) = rising[i - 1], rising[i]
    return round(low_pc + (high_pc - low_pc) * (millivolts - low_mv) / (high_mv - low_mv))


def steps_level(value: int) -> str:
    return "critical" if value <= 10 else "low" if value < 30 else "good" if value <= 80 else "full"


def percent_level(percent: int) -> str:
    return "full" if percent >= 90 else "good" if percent >= 50 else "low" if percent >= 20 else "critical"


def parse_battery(feature: int, params: bytes, gauge: bool = True) -> Battery | None:
    if len(params) < 3:
        return None
    if feature == UNIFIED_BATTERY:
        # Charge, level flags, status
        percent, flags, status = params[0], params[1], params[2]
        level = next((name for bit, name in ((8, "full"), (4, "good"), (2, "low"), (1, "critical")) if flags & bit), "")
        charging = status in (1, 2)
        full = status == 3
        if gauge and percent:
            return Battery(percent=min(percent, 100), level=level, charging=charging, full=full, source="percent")
        return Battery(level=level, charging=charging, full=full, source="level")
    if feature == BATTERY_STATUS:
        # Discharge level, next level, status
        value, status = params[0], params[2]
        charging = status in (1, 2, 4)
        full = status == 3
        source = "percent" if gauge else "steps"
        if full:
            return Battery(percent=100, level="full", full=True, source=source)
        # 0 while it can't measure, such as when charging
        if not value:
            return Battery(charging=charging, source=source)
        level = percent_level(value) if gauge else steps_level(value)
        return Battery(percent=min(value, 100), level=level, charging=charging, source=source)
    if feature == BATTERY_VOLTAGE:
        millivolts = (params[0] << 8) | params[1]
        flags = params[2]
        # Bit 7: on power; bits 0-2: 0 charging, 1 full, 2 fault
        on_power = bool(flags & 0x80)
        charging = on_power and flags & 0x07 == 0
        full = on_power and flags & 0x07 == 1
        percent = voltage_percent(millivolts)
        # Bit 5: critical
        level = "critical" if flags & 0x20 else percent_level(percent)
        return Battery(percent=percent, level=level, charging=charging, full=full, voltage=millivolts, source="voltage")
    return None


def battery_request_function(feature: int) -> int:
    return 1 if feature == UNIFIED_BATTERY else 0


def capability_request_function(feature: int) -> int | None:
    return {UNIFIED_BATTERY: 0, BATTERY_STATUS: 1}.get(feature)


def has_gauge(feature: int, params: bytes) -> bool:
    if len(params) < 2:
        return True
    if feature == UNIFIED_BATTERY:
        # Bit 1: state of charge
        return bool(params[1] & 0x02)
    # Bit 1: mileage, from 10 levels on
    return params[0] >= 10 and bool(params[1] & 0x02)
