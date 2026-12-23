"""Wrappers for cfgmgr32 (PnP configuration manager) win32 API functions"""

from ctypes import POINTER, WINFUNCTYPE, WinDLL, c_int, c_void_p
from ctypes.wintypes import DWORD, HANDLE, LPCWSTR, LPWSTR, ULONG

from core.utils.win32.structs import CM_NOTIFY_FILTER, DEVPROPKEY

cfgmgr32 = WinDLL("cfgmgr32", use_last_error=True)

# DWORD CALLBACK (HCMNOTIFICATION, PVOID Context, CM_NOTIFY_ACTION, PCM_NOTIFY_EVENT_DATA, DWORD EventDataSize)
PCM_NOTIFY_CALLBACK = WINFUNCTYPE(DWORD, HANDLE, c_void_p, c_int, c_void_p, DWORD)

cfgmgr32.CM_Register_Notification.argtypes = [
    POINTER(CM_NOTIFY_FILTER),
    c_void_p,
    PCM_NOTIFY_CALLBACK,
    POINTER(HANDLE),
]
cfgmgr32.CM_Register_Notification.restype = DWORD

cfgmgr32.CM_Unregister_Notification.argtypes = [HANDLE]
cfgmgr32.CM_Unregister_Notification.restype = DWORD

cfgmgr32.CM_Get_Device_ID_List_SizeW.argtypes = [POINTER(ULONG), LPCWSTR, ULONG]
cfgmgr32.CM_Get_Device_ID_List_SizeW.restype = DWORD

cfgmgr32.CM_Get_Device_ID_ListW.argtypes = [LPCWSTR, LPWSTR, ULONG, ULONG]
cfgmgr32.CM_Get_Device_ID_ListW.restype = DWORD

cfgmgr32.CM_Locate_DevNodeW.argtypes = [POINTER(DWORD), LPCWSTR, ULONG]
cfgmgr32.CM_Locate_DevNodeW.restype = DWORD

cfgmgr32.CM_Get_DevNode_PropertyW.argtypes = [
    DWORD,
    POINTER(DEVPROPKEY),
    POINTER(ULONG),
    c_void_p,
    POINTER(ULONG),
    ULONG,
]
cfgmgr32.CM_Get_DevNode_PropertyW.restype = DWORD
