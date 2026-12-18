"""win32 types and structs"""

import ctypes as ct
import uuid
from ctypes import (
    POINTER,
    WINFUNCTYPE,
    c_size_t,
    c_ubyte,
    c_ulonglong,
    c_void_p,
    c_wchar_p,
    wintypes,
)
from ctypes.wintypes import (
    BOOL,
    BYTE,
    DWORD,
    FILETIME,
    HANDLE,
    HBITMAP,
    HBRUSH,
    HICON,
    HINSTANCE,
    HKEY,
    HWND,
    INT,
    LONG,
    LPARAM,
    LPCWSTR,
    LPVOID,
    MAX_PATH,
    UINT,
    ULONG,
    USHORT,
    WCHAR,
    WORD,
    WPARAM,
)

WNDPROC = WINFUNCTYPE(LPARAM, HWND, UINT, WPARAM, LPARAM)
WINEVENTPROC = WINFUNCTYPE(None, HANDLE, DWORD, HWND, LONG, LONG, DWORD, DWORD)
WNDENUMPROC = WINFUNCTYPE(BOOL, HWND, LPARAM)


class OVERLAPPED(ct.Structure):
    """Asynchronous I/O state, using the offset members of the anonymous union."""

    _fields_ = [
        ("Internal", c_size_t),
        ("InternalHigh", c_size_t),
        ("Offset", DWORD),
        ("OffsetHigh", DWORD),
        ("hEvent", HANDLE),
    ]


class MARGINS(ct.Structure):
    _fields_ = [
        ("cxLeftWidth", ct.c_int),
        ("cxRightWidth", ct.c_int),
        ("cyTopHeight", ct.c_int),
        ("cyBottomHeight", ct.c_int),
    ]


class DATA_BLOB(ct.Structure):
    _fields_ = [
        ("cbData", DWORD),
        ("pbData", POINTER(ct.c_char)),
    ]


class SYSTEM_INFO(ct.Structure):
    """Windows SYSTEM_INFO structure for processor information."""

    _fields_ = [
        ("wProcessorArchitecture", WORD),
        ("wReserved", WORD),
        ("dwPageSize", DWORD),
        ("lpMinimumApplicationAddress", LPVOID),
        ("lpMaximumApplicationAddress", LPVOID),
        ("dwActiveProcessorMask", c_size_t),
        ("dwNumberOfProcessors", DWORD),
        ("dwProcessorType", DWORD),
        ("dwAllocationGranularity", DWORD),
        ("wProcessorLevel", WORD),
        ("wProcessorRevision", WORD),
    ]


class MEMORYSTATUSEX(ct.Structure):
    """Windows MEMORYSTATUSEX structure for memory information."""

    _fields_ = [
        ("dwLength", DWORD),
        ("dwMemoryLoad", DWORD),
        ("ullTotalPhys", ct.c_uint64),
        ("ullAvailPhys", ct.c_uint64),
        ("ullTotalPageFile", ct.c_uint64),
        ("ullAvailPageFile", ct.c_uint64),
        ("ullTotalVirtual", ct.c_uint64),
        ("ullAvailVirtual", ct.c_uint64),
        ("ullAvailExtendedVirtual", ct.c_uint64),
    ]


class PERFORMANCE_INFORMATION(ct.Structure):
    """Windows PERFORMANCE_INFORMATION structure for system performance."""

    _fields_ = [
        ("cb", DWORD),
        ("CommitTotal", c_size_t),
        ("CommitLimit", c_size_t),
        ("CommitPeak", c_size_t),
        ("PhysicalTotal", c_size_t),
        ("PhysicalAvailable", c_size_t),
        ("SystemCache", c_size_t),
        ("KernelTotal", c_size_t),
        ("KernelPaged", c_size_t),
        ("KernelNonpaged", c_size_t),
        ("PageSize", c_size_t),
        ("HandleCount", DWORD),
        ("ProcessCount", DWORD),
        ("ThreadCount", DWORD),
    ]


class SYSTEM_MEMORY_LIST_INFORMATION(ct.Structure):
    """Memory list information returned by NtQuerySystemInformation (class 80)."""

    _fields_ = [
        ("ZeroPageCount", c_size_t),
        ("FreePageCount", c_size_t),
        ("ModifiedPageCount", c_size_t),
        ("ModifiedNoWritePageCount", c_size_t),
        ("BadPageCount", c_size_t),
        ("PageCountByPriority", c_size_t * 8),
        ("RepurposedPageCountByPriority", c_size_t * 8),
        ("ModifiedPageCountPageFile", c_size_t),
    ]


class UNICODE_STRING(ct.Structure):
    """Windows UNICODE_STRING structure used by NT APIs."""

    _fields_ = [
        ("Length", USHORT),
        ("MaximumLength", USHORT),
        ("Buffer", c_wchar_p),
    ]


class WNDCLASS(ct.Structure):
    _fields_ = [
        ("style", UINT),
        ("lpfnWndProc", WNDPROC),
        ("cbClsExtra", INT),
        ("cbWndExtra", INT),
        ("hInstance", HINSTANCE),
        ("hIcon", HICON),
        ("hCursor", HANDLE),
        ("hbrBackground", HBRUSH),
        ("lpszMenuName", LPCWSTR),
        ("lpszClassName", LPCWSTR),
    ]


class COPYDATASTRUCT(ct.Structure):
    _fields_ = [
        ("dwData", c_size_t),
        ("cbData", DWORD),
        ("lpData", ct.c_void_p),
    ]


class PROCESSENTRY32(ct.Structure):
    _fields_ = [
        ("dwSize", DWORD),
        ("cntUsage", DWORD),
        ("th32ProcessID", DWORD),
        ("th32DefaultHeapID", LPVOID),
        ("th32ModuleID", DWORD),
        ("cntThreads", DWORD),
        ("th32ParentProcessID", DWORD),
        ("pcPriClassBase", LONG),
        ("dwFlags", DWORD),
        ("szExeFile", WCHAR * MAX_PATH),
    ]


class PROCESS_MEMORY_COUNTERS(ct.Structure):
    _fields_ = [
        ("cb", DWORD),
        ("PageFaultCount", DWORD),
        ("PeakWorkingSetSize", c_size_t),
        ("WorkingSetSize", c_size_t),
        ("QuotaPeakPagedPoolUsage", c_size_t),
        ("QuotaPagedPoolUsage", c_size_t),
        ("QuotaPeakNonPagedPoolUsage", c_size_t),
        ("QuotaNonPagedPoolUsage", c_size_t),
        ("PagefileUsage", c_size_t),
        ("PeakPagefileUsage", c_size_t),
    ]


class GUID(ct.Structure):
    _fields_ = [
        ("Data1", ULONG),
        ("Data2", USHORT),
        ("Data3", USHORT),
        ("Data4", ct.c_ubyte * 8),
    ]

    @classmethod
    def from_string(cls, guid_str: str) -> GUID:
        u = uuid.UUID(guid_str)
        guid = cls(u.time_low, u.time_mid, u.time_hi_version)
        guid.Data4[:] = u.bytes[8:]
        return guid

    def to_uuid(self):
        # fmt: off
        return uuid.UUID(
            bytes=(
                self.Data1.to_bytes(4) +
                self.Data2.to_bytes(2) +
                self.Data3.to_bytes(2) +
                bytes(self.Data4)
            )
        )
        # fmt: on

    def __str__(self):
        return (
            f"{self.Data1:08X}-{self.Data2:04X}-{self.Data3:04X}-"
            + f"{''.join(f'{b:02X}' for b in self.Data4[:2])}-"
            + f"{''.join(f'{b:02X}' for b in self.Data4[2:])}"
        ).lower()


class NOFITYICONDATA_0(ct.Union):
    _fields_ = [
        ("uTimeout", ct.c_uint32),
        ("uVersion", ct.c_uint32),
    ]


class NOTIFYICONDATA(ct.Structure):
    _fields_ = [
        ("cbSize", ct.c_uint32),
        ("hWnd", ct.c_uint32),
        ("uID", ct.c_uint32),
        ("uFlags", ct.c_uint32),
        ("uCallbackMessage", ct.c_uint32),
        ("hIcon", ct.c_uint32),
        ("szTip", ct.c_uint16 * 128),
        ("dwState", ct.c_uint32),
        ("dwStateMask", ct.c_uint32),
        ("szInfo", ct.c_uint16 * 256),
        ("anonymous", NOFITYICONDATA_0),
        ("szInfoTitle", ct.c_uint16 * 64),
        ("dwInfoFlags", ct.c_uint32),
        ("guidItem", GUID),
        ("hBalloonIcon", ct.c_uint32),
    ]


class NOTIFYICONDATAW(ct.Structure):
    """Shell_NotifyIconW's argument, with pointer-sized handles. NOTIFYICONDATA above is the 32-bit form
    that other apps' tray icons arrive in."""

    _fields_ = [
        ("cbSize", DWORD),
        ("hWnd", HWND),
        ("uID", UINT),
        ("uFlags", UINT),
        ("uCallbackMessage", UINT),
        ("hIcon", HICON),
        ("szTip", WCHAR * 128),
        ("dwState", DWORD),
        ("dwStateMask", DWORD),
        ("szInfo", WCHAR * 256),
        ("uVersion", UINT),
        ("szInfoTitle", WCHAR * 64),
        ("dwInfoFlags", DWORD),
        ("guidItem", GUID),
        ("hBalloonIcon", HICON),
    ]


class SHELLTRAYDATA(ct.Structure):
    _fields_ = [
        ("magic_number", ct.c_uint32),
        ("message_type", ct.c_uint32),
        ("icon_data", NOTIFYICONDATA),
    ]


class WINNOTIFYICONIDENTIFIER(ct.Structure):
    _fields_ = [
        ("magic_number", ct.c_uint32),
        ("message", ct.c_uint32),
        ("callback_size", ct.c_uint32),
        ("padding", ct.c_uint32),
        ("window_handle", ct.c_uint32),
        ("uid", ct.c_uint32),
        ("guid_item", GUID),
    ]


class ICONINFO(ct.Structure):
    _fields_ = [
        ("fIcon", BOOL),
        ("xHotspot", DWORD),
        ("yHotspot", DWORD),
        ("hbmMask", HBITMAP),
        ("hbmColor", HBITMAP),
    ]


class BITMAP(ct.Structure):
    _fields_ = [
        ("bmType", LONG),
        ("bmWidth", LONG),
        ("bmHeight", LONG),
        ("bmWidthBytes", LONG),
        ("bmPlanes", WORD),
        ("bmBitsPixel", WORD),
        ("bmBits", LPVOID),
    ]


class BITMAPINFOHEADER(ct.Structure):
    _fields_ = [
        ("biSize", DWORD),
        ("biWidth", LONG),
        ("biHeight", LONG),
        ("biPlanes", WORD),
        ("biBitCount", WORD),
        ("biCompression", DWORD),
        ("biSizeImage", DWORD),
        ("biXPelsPerMeter", LONG),
        ("biYPelsPerMeter", LONG),
        ("biClrUsed", DWORD),
        ("biClrImportant", DWORD),
    ]


class RGBQUAD(ct.Structure):
    _fields_ = [
        ("rgbBlue", BYTE),
        ("rgbGreen", BYTE),
        ("rgbRed", BYTE),
        ("rgbReserved", BYTE),
    ]


class BITMAPINFO(ct.Structure):
    _fields_ = [("bmiHeader", BITMAPINFOHEADER), ("bmiColors", RGBQUAD * 1)]


class WLAN_INTERFACE_INFO(ct.Structure):
    _fields_ = [
        ("InterfaceGuid", GUID),
        ("strInterfaceDescription", WCHAR * 256),
        ("isState", DWORD),
    ]


class WLAN_INTERFACE_INFO_LIST(ct.Structure):
    _fields_ = [
        ("dwNumberOfItems", DWORD),
        ("dwIndex", DWORD),
        ("InterfaceInfo", WLAN_INTERFACE_INFO * 1),
    ]


class WLAN_NOTIFICATION_DATA(ct.Structure):
    _fields_ = [
        ("NotificationSource", DWORD),
        ("NotificationCode", DWORD),
        ("InterfaceGuid", GUID),
        ("dwDataSize", DWORD),
        ("pData", c_void_p),
    ]


WLAN_NOTIFICATION_CALLBACK = WINFUNCTYPE(
    None,
    POINTER(WLAN_NOTIFICATION_DATA),
    c_void_p,
)


class DOT11_SSID(ct.Structure):
    _fields_ = [
        ("uSSIDLength", ULONG),
        ("ucSSID", BYTE * 32),
    ]

    def __str__(self) -> str:
        # Slice the byte array to the length specified and decode
        return bytes(self.ucSSID[: self.uSSIDLength]).decode("utf-8", errors="replace")

    def set_ssid(self, ssid: bytes) -> None:
        if len(ssid) > 32:
            raise ValueError("SSID too long (max 32 bytes)")
        self.uSSIDLength = len(ssid)
        ct.memmove(self.ucSSID, ssid, self.uSSIDLength)


class WLAN_AVAILABLE_NETWORK(ct.Structure):
    _fields_ = [
        ("strProfileName", WCHAR * 256),
        ("dot11Ssid", DOT11_SSID),
        ("dot11BssType", DWORD),
        ("uNumberOfBssids", ULONG),
        ("bNetworkConnectable", BOOL),
        ("wlanNotConnectableReason", DWORD),
        ("uNumberOfPhyTypes", ULONG),
        ("dot11PhyTypes", DWORD * 8),
        ("bMorePhyTypes", BOOL),
        ("wlanSignalQuality", ULONG),
        ("bSecurityEnabled", BOOL),
        ("dot11DefaultAuthAlgorithm", DWORD),
        ("dot11DefaultCipherAlgorithm", DWORD),
        ("dwFlags", DWORD),
        ("dwReserved", DWORD),
    ]


class WLAN_AVAILABLE_NETWORK_LIST(ct.Structure):
    _fields_ = [
        ("dwNumberOfItems", DWORD),
        ("dwIndex", DWORD),
        ("Network", WLAN_AVAILABLE_NETWORK * 1),
    ]


class WLAN_PROFILE_INFO(ct.Structure):
    _fields_ = [
        ("strProfileName", WCHAR * 256),
        ("dwFlags", DWORD),
    ]


class WLAN_PROFILE_INFO_LIST(ct.Structure):
    _fields_ = [
        ("dwNumberOfItems", DWORD),
        ("dwIndex", DWORD),
        # ("ProfileInfo", WLAN_PROFILE_INFO * 10), # Dynamically allocated later
    ]


class WLAN_CONNECTION_NOTIFICATION_DATA(ct.Structure):
    _fields_ = [
        ("wlanConnectionMode", DWORD),
        ("strProfileName", WCHAR * 256),
        ("dot11Ssid", DOT11_SSID),
        ("dot11BssType", DWORD),
        ("bSecurityEnabled", BOOL),
        ("wlanReasonCode", DWORD),
        ("dwFlags", DWORD),
        ("strProfileXml", WCHAR * 1),
    ]


# Structs for DWM (Desktop Window Manager) API
class RECT(ct.Structure):
    _fields_ = [
        ("left", LONG),
        ("top", LONG),
        ("right", LONG),
        ("bottom", LONG),
    ]


class XFORM(ct.Structure):
    _fields_ = [(name, ct.c_float) for name in ("eM11", "eM12", "eM21", "eM22", "eDx", "eDy")]


class RGNDATAHEADER(ct.Structure):
    _fields_ = [("dwSize", DWORD), ("iType", DWORD), ("nCount", DWORD), ("nRgnSize", DWORD), ("rcBound", RECT)]


class RGNDATA(ct.Structure):
    _fields_ = [("rdh", RGNDATAHEADER), ("Buffer", ct.c_char * 1)]


class SIZE(ct.Structure):
    _fields_ = [("cx", LONG), ("cy", LONG)]


class WINDOWPLACEMENT(ct.Structure):
    _fields_ = [
        ("length", UINT),
        ("flags", UINT),
        ("showCmd", UINT),
        ("ptMinPosition", wintypes.POINT),
        ("ptMaxPosition", wintypes.POINT),
        ("rcNormalPosition", RECT),
    ]


class MONITORINFO(ct.Structure):
    _fields_ = [
        ("cbSize", DWORD),
        ("rcMonitor", RECT),
        ("rcWork", RECT),
        ("dwFlags", DWORD),
    ]


class MONITORINFOEXW(MONITORINFO):
    _fields_ = [("szDevice", WCHAR * 32)]


class DISPLAY_DEVICEW(ct.Structure):
    _fields_ = [
        ("cb", DWORD),
        ("DeviceName", WCHAR * 32),
        ("DeviceString", WCHAR * 128),
        ("StateFlags", DWORD),
        ("DeviceID", WCHAR * 128),
        ("DeviceKey", WCHAR * 128),
    ]


class DWM_THUMBNAIL_PROPERTIES(ct.Structure):
    _pack_ = 1
    _fields_ = [
        ("dwFlags", UINT),
        ("rcDestination", RECT),
        ("rcSource", RECT),
        ("opacity", BYTE),
        ("fVisible", BOOL),
        ("fSourceClientAreaOnly", BOOL),
    ]


# Win32 message structure used by Qt native event filter and other components
class MSG(ct.Structure):
    _fields_ = [
        ("hwnd", HWND),
        ("message", UINT),
        ("wParam", WPARAM),
        ("lParam", LPARAM),
        ("time", DWORD),
        ("pt_x", LONG),
        ("pt_y", LONG),
    ]


class NCCALCSIZE_PARAMS(ct.Structure):
    _fields_ = [("rgrc", RECT * 3), ("lppos", c_void_p)]


class TRACKMOUSEEVENT(ct.Structure):
    _fields_ = [("cbSize", DWORD), ("dwFlags", DWORD), ("hwndTrack", HWND), ("dwHoverTime", DWORD)]


# Define SHQUERYRBINFO struct for Recycle Bin info
class SHQUERYRBINFO(ct.Structure):
    _fields_ = [("cbSize", wintypes.DWORD), ("i64Size", ct.c_longlong), ("i64NumItems", ct.c_longlong)]


class SHFILEINFOW(ct.Structure):
    _fields_ = [
        ("hIcon", HICON),
        ("iIcon", INT),
        ("dwAttributes", DWORD),
        ("szDisplayName", WCHAR * MAX_PATH),
        ("szTypeName", WCHAR * 80),
    ]


class SHSTOCKICONINFO(ct.Structure):
    _fields_ = [
        ("cbSize", wintypes.DWORD),
        ("hIcon", wintypes.HICON),
        ("iSysImageIndex", ct.c_int),
        ("iIcon", ct.c_int),
        ("szPath", wintypes.WCHAR * MAX_PATH),
    ]


class MIB_IF_ROW2(ct.Structure):
    """Structure for network interface statistics"""

    _fields_ = [
        ("InterfaceLuid", ct.c_uint64),
        ("InterfaceIndex", DWORD),
        ("InterfaceGuid", BYTE * 16),
        ("Alias", WCHAR * 257),
        ("Description", WCHAR * 257),
        ("PhysicalAddressLength", DWORD),
        ("PhysicalAddress", BYTE * 32),
        ("PermanentPhysicalAddress", BYTE * 32),
        ("Mtu", DWORD),
        ("Type", DWORD),
        ("TunnelType", DWORD),
        ("MediaType", DWORD),
        ("PhysicalMediumType", DWORD),
        ("AccessType", DWORD),
        ("DirectionType", DWORD),
        ("InterfaceAndOperStatusFlags", BYTE),
        ("OperStatus", DWORD),
        ("AdminStatus", DWORD),
        ("MediaConnectState", DWORD),
        ("NetworkGuid", BYTE * 16),
        ("ConnectionType", DWORD),
        ("TransmitLinkSpeed", ct.c_uint64),
        ("ReceiveLinkSpeed", ct.c_uint64),
        ("InOctets", ct.c_uint64),
        ("InUcastPkts", ct.c_uint64),
        ("InNUcastPkts", ct.c_uint64),
        ("InDiscards", ct.c_uint64),
        ("InErrors", ct.c_uint64),
        ("InUnknownProtos", ct.c_uint64),
        ("InUcastOctets", ct.c_uint64),
        ("InMulticastOctets", ct.c_uint64),
        ("InBroadcastOctets", ct.c_uint64),
        ("OutOctets", ct.c_uint64),
        ("OutUcastPkts", ct.c_uint64),
        ("OutNUcastPkts", ct.c_uint64),
        ("OutDiscards", ct.c_uint64),
        ("OutErrors", ct.c_uint64),
        ("OutUcastOctets", ct.c_uint64),
        ("OutMulticastOctets", ct.c_uint64),
        ("OutBroadcastOctets", ct.c_uint64),
        ("OutQLen", ct.c_uint64),
    ]


class SOCKADDR(ct.Structure):
    """Socket address structure"""

    _fields_ = [
        ("sa_family", USHORT),
        ("sa_data", ct.c_char * 14),
    ]


class SOCKADDR_IN(ct.Structure):
    """IPv4 socket address"""

    _fields_ = [
        ("sin_family", USHORT),
        ("sin_port", USHORT),
        ("sin_addr", BYTE * 4),
        ("sin_zero", ct.c_char * 8),
    ]


class SOCKET_ADDRESS(ct.Structure):
    """Socket address with length"""

    _fields_ = [
        ("lpSockaddr", ct.POINTER(SOCKADDR)),
        ("iSockaddrLength", INT),
    ]


class IP_ADAPTER_UNICAST_ADDRESS(ct.Structure):
    """Unicast address for an adapter"""

    pass


IP_ADAPTER_UNICAST_ADDRESS._fields_ = [
    ("Length", ULONG),
    ("Flags", DWORD),
    ("Next", ct.POINTER(IP_ADAPTER_UNICAST_ADDRESS)),
    ("Address", SOCKET_ADDRESS),
    ("PrefixOrigin", INT),
    ("SuffixOrigin", INT),
    ("DadState", INT),
    ("ValidLifetime", ULONG),
    ("PreferredLifetime", ULONG),
    ("LeaseLifetime", ULONG),
    ("OnLinkPrefixLength", BYTE),
]


class IP_ADAPTER_ADDRESSES(ct.Structure):
    """Adapter addresses structure"""

    pass


IP_ADAPTER_ADDRESSES._fields_ = [
    ("Length", ULONG),
    ("IfIndex", DWORD),
    ("Next", ct.POINTER(IP_ADAPTER_ADDRESSES)),
    ("AdapterName", ct.c_char_p),
    ("FirstUnicastAddress", ct.POINTER(IP_ADAPTER_UNICAST_ADDRESS)),
    ("FirstAnycastAddress", ct.c_void_p),
    ("FirstMulticastAddress", ct.c_void_p),
    ("FirstDnsServerAddress", ct.c_void_p),
    ("DnsSuffix", ct.c_wchar_p),
    ("Description", ct.c_wchar_p),
    ("FriendlyName", ct.c_wchar_p),
    ("PhysicalAddress", BYTE * 8),  # MAX_ADAPTER_ADDRESS_LENGTH
    ("PhysicalAddressLength", DWORD),
    ("Flags", DWORD),
    ("Mtu", DWORD),
    ("IfType", DWORD),
    ("OperStatus", DWORD),
]


class SYSTEM_POWER_STATUS(ct.Structure):
    """Basic battery info from GetSystemPowerStatus."""

    _fields_ = [
        ("ACLineStatus", BYTE),
        ("BatteryFlag", BYTE),
        ("BatteryLifePercent", BYTE),
        ("SystemStatusFlag", BYTE),
        ("BatteryLifeTime", DWORD),
        ("BatteryFullLifeTime", DWORD),
    ]


class BATTERY_QUERY_INFORMATION(ct.Structure):
    """Query structure for battery information IOCTL."""

    _fields_ = [
        ("BatteryTag", ULONG),
        ("InformationLevel", ct.c_int),
        ("AtRate", LONG),
    ]


class BATTERY_INFORMATION(ct.Structure):
    """Battery information structure returned by IOCTL."""

    _fields_ = [
        ("Capabilities", ULONG),
        ("Technology", ct.c_ubyte),
        ("Reserved", ct.c_ubyte * 3),
        ("Chemistry", ct.c_char * 4),
        ("DesignedCapacity", ULONG),
        ("FullChargedCapacity", ULONG),
        ("DefaultAlert1", ULONG),
        ("DefaultAlert2", ULONG),
        ("CriticalBias", ULONG),
        ("CycleCount", ULONG),
    ]


class BATTERY_WAIT_STATUS(ct.Structure):
    """Wait status structure for battery status IOCTL."""

    _fields_ = [
        ("BatteryTag", ULONG),
        ("Timeout", ULONG),
        ("PowerState", ULONG),
        ("LowCapacity", ULONG),
        ("HighCapacity", ULONG),
    ]


class BATTERY_STATUS(ct.Structure):
    """Battery status structure returned by IOCTL."""

    _fields_ = [
        ("PowerState", ULONG),
        ("Capacity", ULONG),
        ("Voltage", ULONG),
        ("Rate", LONG),  # Signed! Negative = discharging
    ]


class SP_DEVICE_INTERFACE_DATA(ct.Structure):
    """SetupAPI device interface data structure."""

    _fields_ = [
        ("cbSize", DWORD),
        ("InterfaceClassGuid", GUID),
        ("Flags", DWORD),
        ("Reserved", ct.POINTER(ULONG)),
    ]


class SP_DEVICE_INTERFACE_DETAIL_DATA_W(ct.Structure):
    """SetupAPI device interface detail data (variable length)."""

    _fields_ = [
        ("cbSize", DWORD),
        ("DevicePath", WCHAR * 1),  # Variable length
    ]


class HIDD_ATTRIBUTES(ct.Structure):
    _fields_ = [
        ("Size", ULONG),
        ("VendorID", USHORT),
        ("ProductID", USHORT),
        ("VersionNumber", USHORT),
    ]


class HIDP_CAPS(ct.Structure):
    _fields_ = [
        ("Usage", USHORT),
        ("UsagePage", USHORT),
        ("InputReportByteLength", USHORT),
        ("OutputReportByteLength", USHORT),
        ("FeatureReportByteLength", USHORT),
        ("Reserved", USHORT * 17),
        ("NumberLinkCollectionNodes", USHORT),
        ("NumberInputButtonCaps", USHORT),
        ("NumberInputValueCaps", USHORT),
        ("NumberInputDataIndices", USHORT),
        ("NumberOutputButtonCaps", USHORT),
        ("NumberOutputValueCaps", USHORT),
        ("NumberOutputDataIndices", USHORT),
        ("NumberFeatureButtonCaps", USHORT),
        ("NumberFeatureValueCaps", USHORT),
        ("NumberFeatureDataIndices", USHORT),
    ]


class CM_NOTIFY_FILTER_U(ct.Union):
    """The union u of CM_NOTIFY_FILTER, with each one-member struct of the SDK's flattened into its member."""

    _fields_ = [
        ("ClassGuid", GUID),
        ("hTarget", HANDLE),
        ("InstanceId", WCHAR * 200),  # MAX_DEVICE_ID_LEN
    ]


class CM_NOTIFY_FILTER(ct.Structure):
    _fields_ = [
        ("cbSize", DWORD),
        ("Flags", DWORD),
        ("FilterType", INT),
        ("Reserved", DWORD),
        ("u", CM_NOTIFY_FILTER_U),
    ]


class PDH_FMT_COUNTERVALUE_LARGE(ct.Structure):
    """PDH counter value for large integer format."""

    _fields_ = [
        ("CStatus", DWORD),
        ("padding", DWORD),
        ("largeValue", ct.c_longlong),
    ]


class PDH_FMT_COUNTERVALUE_DOUBLE(ct.Structure):
    """PDH counter value for double format."""

    _fields_ = [
        ("CStatus", DWORD),
        ("padding", DWORD),
        ("doubleValue", ct.c_double),
    ]


class SHELLEXECUTEINFO(ct.Structure):
    _fields_ = [
        ("cbSize", DWORD),
        ("fMask", ct.c_ulong),
        ("hwnd", HWND),
        ("lpVerb", LPCWSTR),
        ("lpFile", LPCWSTR),
        ("lpParameters", LPCWSTR),
        ("lpDirectory", LPCWSTR),
        ("nShow", ct.c_int),
        ("hInstApp", HINSTANCE),
        ("lpIDList", c_void_p),
        ("lpClass", LPCWSTR),
        ("hkeyClass", HKEY),
        ("dwHotKey", DWORD),
        ("hIconOrMonitor", HANDLE),
        ("hProcess", HANDLE),
    ]


class APPBARDATA(ct.Structure):
    _fields_ = [
        ("cbSize", DWORD),
        ("hWnd", HWND),
        ("uCallbackMessage", UINT),
        ("uEdge", UINT),
        ("rc", wintypes.RECT),
        ("lParam", LPARAM),
    ]


class WIN32_FIND_DATAW(ct.Structure):
    _fields_ = [
        ("dwFileAttributes", DWORD),
        ("ftCreationTime", FILETIME),
        ("ftLastAccessTime", FILETIME),
        ("ftLastWriteTime", FILETIME),
        ("nFileSizeHigh", DWORD),
        ("nFileSizeLow", DWORD),
        ("dwReserved0", DWORD),
        ("dwReserved1", DWORD),
        ("cFileName", WCHAR * MAX_PATH),
        ("cAlternateFileName", WCHAR * 14),
    ]


class MOUSEINPUT(ct.Structure):
    _fields_ = [
        ("dx", LONG),
        ("dy", LONG),
        ("mouseData", DWORD),
        ("dwFlags", DWORD),
        ("time", DWORD),
        ("dwExtraInfo", c_size_t),
    ]


class KEYBDINPUT(ct.Structure):
    _fields_ = [
        ("wVk", WORD),
        ("wScan", WORD),
        ("dwFlags", DWORD),
        ("time", DWORD),
        ("dwExtraInfo", c_size_t),
    ]


class HARDWAREINPUT(ct.Structure):
    _fields_ = [
        ("uMsg", DWORD),
        ("wParamL", WORD),
        ("wParamH", WORD),
    ]


class INPUT_UNION(ct.Union):
    _fields_ = [
        ("mi", MOUSEINPUT),
        ("ki", KEYBDINPUT),
        ("hi", HARDWAREINPUT),
    ]


class INPUT(ct.Structure):
    _anonymous_ = ("_input",)
    _fields_ = [
        ("type", DWORD),
        ("_input", INPUT_UNION),
    ]


class PROPERTYKEY(ct.Structure):
    _fields_ = [("fmtid", GUID), ("pid", DWORD)]


class BLOB(ct.Structure):
    _fields_ = [("cbSize", ULONG), ("pBlobData", POINTER(c_ubyte))]


class PROPVARIANT_UNION(ct.Union):
    _fields_ = [
        ("pwszVal", wintypes.LPWSTR),
        ("pszVal", wintypes.LPSTR),
        ("ulVal", ULONG),
        ("uhVal", c_ulonglong),
        ("boolVal", wintypes.VARIANT_BOOL),
        ("puuid", ct.POINTER(GUID)),
        ("blob", BLOB),
    ]


class PROPVARIANT(ct.Structure):
    _anonymous_ = ("data",)
    _fields_ = [
        ("vt", USHORT),
        ("wReserved1", WORD),
        ("wReserved2", WORD),
        ("wReserved3", WORD),
        ("data", PROPVARIANT_UNION),
    ]


class COORD(ct.Structure):
    _fields_ = [("X", wintypes.SHORT), ("Y", wintypes.SHORT)]


class STARTUPINFOW(ct.Structure):
    _fields_ = [
        ("cb", DWORD),
        ("lpReserved", wintypes.LPWSTR),
        ("lpDesktop", wintypes.LPWSTR),
        ("lpTitle", wintypes.LPWSTR),
        ("dwX", DWORD),
        ("dwY", DWORD),
        ("dwXSize", DWORD),
        ("dwYSize", DWORD),
        ("dwXCountChars", DWORD),
        ("dwYCountChars", DWORD),
        ("dwFillAttribute", DWORD),
        ("dwFlags", DWORD),
        ("wShowWindow", WORD),
        ("cbReserved2", WORD),
        ("lpReserved2", POINTER(c_ubyte)),
        ("hStdInput", HANDLE),
        ("hStdOutput", HANDLE),
        ("hStdError", HANDLE),
    ]


class STARTUPINFOEXW(ct.Structure):
    _fields_ = [("StartupInfo", STARTUPINFOW), ("lpAttributeList", LPVOID)]


class PROCESS_INFORMATION(ct.Structure):
    _fields_ = [
        ("hProcess", HANDLE),
        ("hThread", HANDLE),
        ("dwProcessId", DWORD),
        ("dwThreadId", DWORD),
    ]


class POWERBROADCAST_SETTING(ct.Structure):
    _fields_ = [
        ("PowerSetting", GUID),
        ("DataLength", DWORD),
        ("Data", c_ubyte * 1),
    ]


DEVICE_NOTIFY_CALLBACK_ROUTINE = WINFUNCTYPE(ULONG, c_void_p, ULONG, POINTER(POWERBROADCAST_SETTING))


class DEVICE_NOTIFY_SUBSCRIBE_PARAMETERS(ct.Structure):
    _fields_ = [
        ("Callback", DEVICE_NOTIFY_CALLBACK_ROUTINE),
        ("Context", c_void_p),
    ]


# mmreg.h packs the wave format structs to 1 byte: WAVEFORMATEX is 18 bytes with no trailing padding
class WAVEFORMATEX(ct.Structure):
    _pack_ = 1
    _fields_ = [
        ("wFormatTag", WORD),
        ("nChannels", WORD),
        ("nSamplesPerSec", DWORD),
        ("nAvgBytesPerSec", DWORD),
        ("nBlockAlign", WORD),
        ("wBitsPerSample", WORD),
        ("cbSize", WORD),
    ]


class WAVEFORMATEXTENSIBLE(ct.Structure):
    _pack_ = 1
    _fields_ = [
        ("Format", WAVEFORMATEX),
        ("wValidBitsPerSample", WORD),
        ("dwChannelMask", DWORD),
        ("SubFormat", GUID),
    ]


class LUID(ct.Structure):
    _fields_ = [("LowPart", DWORD), ("HighPart", LONG)]


class LUID_AND_ATTRIBUTES(ct.Structure):
    _fields_ = [("Luid", LUID), ("Attributes", DWORD)]


class TOKEN_PRIVILEGES(ct.Structure):
    _fields_ = [("PrivilegeCount", DWORD), ("Privileges", LUID_AND_ATTRIBUTES * 1)]


class SID_AND_ATTRIBUTES(ct.Structure):
    _fields_ = [("Sid", c_void_p), ("Attributes", DWORD)]


class TOKEN_USER(ct.Structure):
    _fields_ = [("User", SID_AND_ATTRIBUTES)]


class TOKEN_GROUPS(ct.Structure):
    _fields_ = [("GroupCount", DWORD), ("Groups", SID_AND_ATTRIBUTES * 1)]


class DXGI_ADAPTER_DESC(ct.Structure):
    _fields_ = [
        ("Description", WCHAR * 128),
        ("VendorId", UINT),
        ("DeviceId", UINT),
        ("SubSysId", UINT),
        ("Revision", UINT),
        ("DedicatedVideoMemory", c_size_t),
        ("DedicatedSystemMemory", c_size_t),
        ("SharedSystemMemory", c_size_t),
        ("AdapterLuid", LUID),
    ]


class D3D11_BOX(ct.Structure):
    _fields_ = [
        ("left", UINT),
        ("top", UINT),
        ("front", UINT),
        ("right", UINT),
        ("bottom", UINT),
        ("back", UINT),
    ]


class PDH_FMT_COUNTERVALUE_ITEM_W(ct.Structure):
    _fields_ = [("szName", wintypes.LPWSTR), ("FmtValue", PDH_FMT_COUNTERVALUE_DOUBLE)]


class SYSTEMTIME(ct.Structure):
    _fields_ = [
        ("wYear", WORD),
        ("wMonth", WORD),
        ("wDayOfWeek", WORD),
        ("wDay", WORD),
        ("wHour", WORD),
        ("wMinute", WORD),
        ("wSecond", WORD),
        ("wMilliseconds", WORD),
    ]


# The records of srumapi.dll, which no header declares
class SRU_STATS_FIELD(ct.Structure):
    _fields_ = [
        ("Id", DWORD),
        ("Type", DWORD),
        ("Value", c_ulonglong),
        ("Data", c_void_p),
    ]


class SRU_STATS_RECORD(ct.Structure):
    _fields_ = [
        ("TimeStamp", SYSTEMTIME),
        ("Flags", DWORD),
        ("AppId", wintypes.LPCWSTR),
        ("UserIdLength", DWORD),
        ("UserId", c_void_p),
        ("FieldCount", DWORD),
        ("Fields", POINTER(SRU_STATS_FIELD)),
    ]


class SRU_STATS_RECORD_SET(ct.Structure):
    _fields_ = [("Count", DWORD), ("Records", POINTER(SRU_STATS_RECORD))]


class BLUETOOTH_DEVICE_INFO(ct.Structure):
    _fields_ = [
        ("dwSize", DWORD),
        ("Address", c_ulonglong),
        ("ulClassofDevice", ULONG),
        ("fConnected", BOOL),
        ("fRemembered", BOOL),
        ("fAuthenticated", BOOL),
        ("stLastSeen", SYSTEMTIME),
        ("stLastUsed", SYSTEMTIME),
        ("szName", WCHAR * 248),
    ]


class BLUETOOTH_DEVICE_SEARCH_PARAMS(ct.Structure):
    _fields_ = [
        ("dwSize", DWORD),
        ("fReturnAuthenticated", BOOL),
        ("fReturnRemembered", BOOL),
        ("fReturnUnknown", BOOL),
        ("fReturnConnected", BOOL),
        ("fIssueInquiry", BOOL),
        ("cTimeoutMultiplier", c_ubyte),
        ("hRadio", HANDLE),
    ]


class BLUETOOTH_FIND_RADIO_PARAMS(ct.Structure):
    _fields_ = [("dwSize", DWORD)]


class DEVPROPKEY(ct.Structure):
    _fields_ = [("fmtid", GUID), ("pid", ULONG)]


class KSPROPERTY(ct.Structure):
    _fields_ = [("Set", GUID), ("Id", ULONG), ("Flags", ULONG)]


class STORAGE_DEVICE_NUMBER(ct.Structure):
    _fields_ = [("DeviceType", DWORD), ("DeviceNumber", DWORD), ("PartitionNumber", DWORD)]


class STORAGE_PREDICT_FAILURE(ct.Structure):
    _fields_ = [("PredictFailure", DWORD), ("VendorSpecific", BYTE * 512)]


class STORAGE_PROPERTY_QUERY(ct.Structure):
    _fields_ = [("PropertyId", ct.c_int), ("QueryType", ct.c_int), ("AdditionalParameters", BYTE * 1)]


class STORAGE_DEVICE_DESCRIPTOR(ct.Structure):
    _fields_ = [
        ("Version", DWORD),
        ("Size", DWORD),
        ("DeviceType", BYTE),
        ("DeviceTypeModifier", BYTE),
        ("RemovableMedia", ct.c_ubyte),
        ("CommandQueueing", ct.c_ubyte),
        ("VendorIdOffset", DWORD),
        ("ProductIdOffset", DWORD),
        ("ProductRevisionOffset", DWORD),
        ("SerialNumberOffset", DWORD),
        ("BusType", ct.c_int),
        ("RawPropertiesLength", DWORD),
        ("RawDeviceProperties", BYTE * 1),
    ]


class DEVICE_SEEK_PENALTY_DESCRIPTOR(ct.Structure):
    _fields_ = [("Version", DWORD), ("Size", DWORD), ("IncursSeekPenalty", ct.c_ubyte)]


class STORAGE_TEMPERATURE_INFO(ct.Structure):
    _fields_ = [
        ("Index", WORD),
        ("Temperature", ct.c_short),
        ("OverThreshold", ct.c_short),
        ("UnderThreshold", ct.c_short),
        ("OverThresholdChangable", ct.c_ubyte),
        ("UnderThresholdChangable", ct.c_ubyte),
        ("EventGenerated", ct.c_ubyte),
        ("Reserved0", BYTE),
        ("Reserved1", DWORD),
    ]


class STORAGE_TEMPERATURE_DATA_DESCRIPTOR(ct.Structure):
    _fields_ = [
        ("Version", DWORD),
        ("Size", DWORD),
        ("CriticalTemperature", ct.c_short),
        ("WarningTemperature", ct.c_short),
        ("InfoCount", WORD),
        ("Reserved0", BYTE * 2),
        ("Reserved1", DWORD * 2),
        ("TemperatureInfo", STORAGE_TEMPERATURE_INFO * 1),
    ]


class STORAGE_PROTOCOL_SPECIFIC_DATA(ct.Structure):
    _fields_ = [
        ("ProtocolType", ct.c_int),
        ("DataType", DWORD),
        ("ProtocolDataRequestValue", DWORD),
        ("ProtocolDataRequestSubValue", DWORD),
        ("ProtocolDataOffset", DWORD),
        ("ProtocolDataLength", DWORD),
        ("FixedProtocolReturnData", DWORD),
        ("ProtocolDataRequestSubValue2", DWORD),
        ("ProtocolDataRequestSubValue3", DWORD),
        ("ProtocolDataRequestSubValue4", DWORD),
    ]


class STORAGE_PROTOCOL_DATA_DESCRIPTOR(ct.Structure):
    _fields_ = [("Version", DWORD), ("Size", DWORD), ("ProtocolSpecificData", STORAGE_PROTOCOL_SPECIFIC_DATA)]
