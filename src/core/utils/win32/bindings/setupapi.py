"""Bindings for SetupAPI functions (device enumeration)."""

from ctypes import POINTER, Array, WinDLL, c_char, c_void_p
from ctypes.wintypes import BOOL, DWORD, HANDLE, HWND, LPCWSTR

from core.utils.win32.structs import GUID, SP_DEVICE_INTERFACE_DATA
from core.utils.win32.typecheck import CArgObject

setupapi = WinDLL("setupapi", use_last_error=True)

# SetupDiGetClassDevsW - Get device information set
setupapi.SetupDiGetClassDevsW.argtypes = [POINTER(GUID), LPCWSTR, HWND, DWORD]
setupapi.SetupDiGetClassDevsW.restype = HANDLE

# SetupDiEnumDeviceInterfaces - Enumerate device interfaces
setupapi.SetupDiEnumDeviceInterfaces.argtypes = [
    HANDLE,
    c_void_p,
    POINTER(GUID),
    DWORD,
    POINTER(SP_DEVICE_INTERFACE_DATA),
]
setupapi.SetupDiEnumDeviceInterfaces.restype = BOOL

# SetupDiGetDeviceInterfaceDetailW - Get device interface details
setupapi.SetupDiGetDeviceInterfaceDetailW.argtypes = [
    HANDLE,
    POINTER(SP_DEVICE_INTERFACE_DATA),
    c_void_p,
    DWORD,
    POINTER(DWORD),
    c_void_p,
]
setupapi.SetupDiGetDeviceInterfaceDetailW.restype = BOOL

# SetupDiDestroyDeviceInfoList - Destroy device info list
setupapi.SetupDiDestroyDeviceInfoList.argtypes = [HANDLE]
setupapi.SetupDiDestroyDeviceInfoList.restype = BOOL


def SetupDiGetClassDevs(
    ClassGuid: CArgObject | None, Enumerator: str | None, hwndParent: int | None, Flags: int
) -> int:
    return setupapi.SetupDiGetClassDevsW(ClassGuid, Enumerator, hwndParent, Flags)


def SetupDiEnumDeviceInterfaces(
    DeviceInfoSet: int,
    DeviceInfoData: CArgObject | None,
    InterfaceClassGuid: CArgObject,
    MemberIndex: int,
    DeviceInterfaceData: CArgObject,
) -> bool:
    return bool(
        setupapi.SetupDiEnumDeviceInterfaces(
            DeviceInfoSet, DeviceInfoData, InterfaceClassGuid, MemberIndex, DeviceInterfaceData
        )
    )


def SetupDiGetDeviceInterfaceDetail(
    DeviceInfoSet: int,
    DeviceInterfaceData: CArgObject,
    DeviceInterfaceDetailData: Array[c_char] | None,
    DeviceInterfaceDetailDataSize: int,
    RequiredSize: CArgObject | None,
    DeviceInfoData: CArgObject | None,
) -> bool:
    return bool(
        setupapi.SetupDiGetDeviceInterfaceDetailW(
            DeviceInfoSet,
            DeviceInterfaceData,
            DeviceInterfaceDetailData,
            DeviceInterfaceDetailDataSize,
            RequiredSize,
            DeviceInfoData,
        )
    )


def SetupDiDestroyDeviceInfoList(DeviceInfoSet: int) -> bool:
    return bool(setupapi.SetupDiDestroyDeviceInfoList(DeviceInfoSet))
