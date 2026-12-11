"""The Addons window's settings, shared with yasbc and YASB."""

import contextlib
import json
from dataclasses import asdict, dataclass, fields
from typing import Any, cast

from core.utils.system import app_data_path

SETTINGS_FILE = "addons/settings.json"


@dataclass(frozen=True, slots=True)
class Settings:
    count_installs: bool = True
    check_updates: bool = True
    notice_seen: bool = False


def load() -> Settings:
    """The saved settings, or the defaults."""
    try:
        data = json.loads(app_data_path(SETTINGS_FILE).read_bytes())
    except OSError, ValueError:
        return Settings()
    if not isinstance(data, dict):
        return Settings()
    saved = cast(dict[str, Any], data)
    names = {field.name for field in fields(Settings)}
    return Settings(**{name: value for name, value in saved.items() if name in names and isinstance(value, bool)})


def save(settings: Settings) -> bool:
    """Writes the settings; False when that fails."""
    target = app_data_path(SETTINGS_FILE)
    # Write then rename, so the file is never half written
    staging = target.with_name(f"{target.name}.partial")
    try:
        staging.write_text(json.dumps(asdict(settings), indent=2), encoding="utf-8")
        staging.replace(target)
    except OSError:
        with contextlib.suppress(OSError):
            staging.unlink(missing_ok=True)
        return False
    return True
