"""Wrappers for srumapi (System Resource Usage Monitor) win32 API functions, the usage record behind Windows Settings.

Undocumented. COM must be initialized on the calling thread.
"""

from ctypes import POINTER, WinDLL, c_ulonglong
from ctypes.wintypes import DWORD

from core.utils.win32.structs import SRU_STATS_RECORD, SRU_STATS_RECORD_SET, SYSTEMTIME
from core.utils.win32.typecheck import CArgObject, CPointer

srumapi = WinDLL("srumapi", use_last_error=True)

srumapi.SruQueryStats.argtypes = [
    DWORD,  # Provider
    POINTER(SYSTEMTIME),  # StartTime, UTC
    POINTER(SYSTEMTIME),  # EndTime, UTC
    DWORD,  # Flags
    POINTER(POINTER(SRU_STATS_RECORD_SET)),  # RecordSet, NULL when nothing was found
]
srumapi.SruQueryStats.restype = DWORD

srumapi.SruFreeRecordSet.argtypes = [POINTER(SRU_STATS_RECORD_SET)]
srumapi.SruFreeRecordSet.restype = None

# Not in the first versions of srumapi.dll
try:
    srumapi.SruRetrieveEnergyRecord.argtypes = [
        POINTER(SRU_STATS_RECORD),  # Record
        POINTER(DWORD),  # State
        POINTER(DWORD),  # Components, a bit for each energy
        POINTER(DWORD),  # EnergyCount
        POINTER(POINTER(c_ulonglong)),  # Energies, inside the record
    ]
    srumapi.SruRetrieveEnergyRecord.restype = DWORD
except AttributeError:
    pass


def SruQueryStats(Provider: int, StartTime: CArgObject, EndTime: CArgObject, Flags: int, RecordSet: CArgObject) -> int:
    return srumapi.SruQueryStats(Provider, StartTime, EndTime, Flags, RecordSet)


def SruFreeRecordSet(RecordSet: CPointer[SRU_STATS_RECORD_SET]) -> None:
    srumapi.SruFreeRecordSet(RecordSet)


def SruRetrieveEnergyRecord(
    Record: CArgObject,
    State: CArgObject,
    Components: CArgObject,
    EnergyCount: CArgObject,
    Energies: CArgObject,
) -> int:
    return srumapi.SruRetrieveEnergyRecord(Record, State, Components, EnergyCount, Energies)
