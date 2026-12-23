"""Wrappers for crypt32 win32 API functions"""

from ctypes import POINTER, WinDLL, WinError, byref, c_char, c_void_p, cast, create_string_buffer, string_at
from ctypes.wintypes import BOOL, DWORD, LPCWSTR, LPWSTR

from core.utils.win32.bindings.kernel32 import GetLastError, kernel32
from core.utils.win32.constants import CRYPTPROTECT_UI_FORBIDDEN
from core.utils.win32.structs import DATA_BLOB

crypt32 = WinDLL("crypt32", use_last_error=True)

crypt32.CryptProtectData.argtypes = [
    POINTER(DATA_BLOB),
    LPCWSTR,
    POINTER(DATA_BLOB),
    c_void_p,
    c_void_p,
    DWORD,
    POINTER(DATA_BLOB),
]
crypt32.CryptProtectData.restype = BOOL

crypt32.CryptUnprotectData.argtypes = [
    POINTER(DATA_BLOB),
    POINTER(LPWSTR),
    POINTER(DATA_BLOB),
    c_void_p,
    c_void_p,
    DWORD,
    POINTER(DATA_BLOB),
]
crypt32.CryptUnprotectData.restype = BOOL


def _blob(data: bytes) -> tuple[DATA_BLOB, object]:
    """A DATA_BLOB of the data, and the buffer it points at, which must stay alive while it is used."""
    buffer = create_string_buffer(data, len(data))
    return DATA_BLOB(len(data), cast(buffer, POINTER(c_char))), buffer


def _take(blob: DATA_BLOB) -> bytes:
    """The bytes of a blob crypt32 allocated, which is then freed."""
    try:
        return string_at(blob.pbData, blob.cbData)
    finally:
        if blob.pbData:
            kernel32.LocalFree(blob.pbData)


def CryptProtectData(data: bytes, entropy: bytes) -> bytes:
    """The data encrypted for the current Windows user. The entropy is a fixed label, not a password: data
    encrypted with one label can't be read with another."""
    source, _source_buffer = _blob(data)
    label, _label_buffer = _blob(entropy)
    output = DATA_BLOB()
    if not crypt32.CryptProtectData(
        byref(source), None, byref(label), None, None, CRYPTPROTECT_UI_FORBIDDEN, byref(output)
    ):
        raise WinError(GetLastError())
    return _take(output)


def CryptUnprotectData(data: bytes, entropy: bytes) -> bytes:
    """Data CryptProtectData encrypted with the same entropy. Fails for another Windows user, on another PC, or
    with another label."""
    source, _source_buffer = _blob(data)
    label, _label_buffer = _blob(entropy)
    output = DATA_BLOB()
    if not crypt32.CryptUnprotectData(
        byref(source), None, byref(label), None, None, CRYPTPROTECT_UI_FORBIDDEN, byref(output)
    ):
        raise WinError(GetLastError())
    return _take(output)
