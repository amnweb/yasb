"""System Resource Usage Monitor (srumapi.dll), the usage record behind Windows Settings. Undocumented."""

from ctypes import POINTER, WinDLL, c_ulonglong
from ctypes.wintypes import DWORD

from core.utils.win32.structs import SRU_STATS_RECORD, SRU_STATS_RECORD_SET, SYSTEMTIME
from core.utils.win32.typecheck import CArgObject, CPointer


class SrumLibrary:
    """Raises OSError or AttributeError when this Windows doesn't have it. COM must be initialized on the thread."""

    def __init__(self) -> None:
        self._dll = WinDLL("srumapi.dll", use_last_error=True)
        self._dll.SruQueryStats.argtypes = [
            DWORD,  # Provider
            POINTER(SYSTEMTIME),  # StartTime, UTC
            POINTER(SYSTEMTIME),  # EndTime, UTC
            DWORD,  # Flags
            POINTER(POINTER(SRU_STATS_RECORD_SET)),  # RecordSet, NULL when nothing was found
        ]
        self._dll.SruQueryStats.restype = DWORD
        self._dll.SruFreeRecordSet.argtypes = [POINTER(SRU_STATS_RECORD_SET)]
        self._dll.SruFreeRecordSet.restype = None
        self._dll.SruRetrieveEnergyRecord.argtypes = [
            POINTER(SRU_STATS_RECORD),  # Record
            POINTER(DWORD),  # State
            POINTER(DWORD),  # Components, a bit for each energy
            POINTER(DWORD),  # EnergyCount
            POINTER(POINTER(c_ulonglong)),  # Energies, inside the record
        ]
        self._dll.SruRetrieveEnergyRecord.restype = DWORD

    def SruQueryStats(
        self, Provider: int, StartTime: CArgObject, EndTime: CArgObject, Flags: int, RecordSet: CArgObject
    ) -> int:
        return self._dll.SruQueryStats(Provider, StartTime, EndTime, Flags, RecordSet)

    def SruFreeRecordSet(self, RecordSet: CPointer[SRU_STATS_RECORD_SET]) -> None:
        self._dll.SruFreeRecordSet(RecordSet)

    def SruRetrieveEnergyRecord(
        self,
        Record: CArgObject,
        State: CArgObject,
        Components: CArgObject,
        EnergyCount: CArgObject,
        Energies: CArgObject,
    ) -> int:
        return self._dll.SruRetrieveEnergyRecord(Record, State, Components, EnergyCount, Energies)
