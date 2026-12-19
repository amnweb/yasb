"""Bindings for hid.dll (HID device attributes and capabilities)."""

from ctypes import POINTER, WinDLL, c_void_p
from ctypes.wintypes import BOOLEAN, HANDLE, LONG

from core.utils.win32.structs import GUID, HIDD_ATTRIBUTES, HIDP_CAPS

hid = WinDLL("hid", use_last_error=True)

hid.HidD_GetHidGuid.argtypes = [POINTER(GUID)]
hid.HidD_GetHidGuid.restype = None

hid.HidD_GetAttributes.argtypes = [HANDLE, POINTER(HIDD_ATTRIBUTES)]
hid.HidD_GetAttributes.restype = BOOLEAN

hid.HidD_GetPreparsedData.argtypes = [HANDLE, POINTER(c_void_p)]
hid.HidD_GetPreparsedData.restype = BOOLEAN

hid.HidD_FreePreparsedData.argtypes = [c_void_p]
hid.HidD_FreePreparsedData.restype = BOOLEAN

hid.HidP_GetCaps.argtypes = [c_void_p, POINTER(HIDP_CAPS)]
hid.HidP_GetCaps.restype = LONG
