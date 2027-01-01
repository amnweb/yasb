"""Shared HTTP URL validation, thread-local TLS context reuse, and bounded reads."""

import json
import ssl
import threading
import urllib.parse
from typing import Any

LOOPBACK_HOSTS = frozenset({"127.0.0.1", "localhost", "::1"})
HTTP_SCHEMES = frozenset({"http", "https"})

_tls = threading.local()


class ResponseTooLargeError(ValueError):
    """Raised when an HTTP response exceeds the configured byte limit."""


def ssl_context(*, verify: bool = True) -> ssl.SSLContext:
    """Return a cached thread-local TLS 1.2+ SSLContext."""
    contexts: dict[bool, ssl.SSLContext] | None = getattr(_tls, "ssl_contexts", None)
    if contexts is None:
        contexts = {}
        _tls.ssl_contexts = contexts
    cached = contexts.get(verify)
    if cached is not None:
        return cached
    context = ssl.create_default_context()
    context.minimum_version = ssl.TLSVersion.TLSv1_2
    if not verify:
        context.check_hostname = False
        context.verify_mode = ssl.CERT_NONE
    contexts[verify] = context
    return context


def is_valid_http_parts(parsed: urllib.parse.SplitResult, *, allow_http_remote: bool = True) -> bool:
    """Return True when parsed URL is https, or http (loopback-only if allow_http_remote is False)."""
    scheme = parsed.scheme.lower()
    if scheme not in HTTP_SCHEMES:
        return False
    hostname = parsed.hostname
    if not hostname or not parsed.netloc:
        return False
    if scheme == "http" and not allow_http_remote:
        return hostname.lower() in LOOPBACK_HOSTS
    return True


def safe_urlsplit(url: str) -> urllib.parse.SplitResult | None:
    """Split a URL string, returning None if malformed (for example invalid IPv6 brackets)."""
    try:
        return urllib.parse.urlsplit(url)
    except ValueError:
        return None


def is_valid_http_url(url: str, *, allow_http_remote: bool = True) -> bool:
    """Validate an http/https URL string without raising on malformed brackets."""
    parsed = safe_urlsplit(url)
    if parsed is None:
        return False
    return is_valid_http_parts(parsed, allow_http_remote=allow_http_remote)


def read_bounded_json(response: Any, max_bytes: int, too_large_message: str = "Response too large") -> Any:
    """Read up to max_bytes from an HTTP response and decode UTF-8 JSON."""
    raw = response.read(max_bytes + 1)
    if len(raw) > max_bytes:
        raise ResponseTooLargeError(too_large_message)
    return json.loads(raw.decode("utf-8"))
