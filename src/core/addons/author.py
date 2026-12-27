"""Statistics and avatar for the author page."""

import json
from collections.abc import Sequence
from datetime import date, timedelta
from itertools import batched
from pathlib import Path
from typing import Any

from core.addons.operations import GITHUB, SUMMARY_EVERY, kept
from core.utils.system import app_data_path
from settings import YASB_ADDONS_MIRROR

STATS_URL = f"{YASB_ADDONS_MIRROR}/stats.json"
AVATAR_EVERY = 7 * 24 * 60 * 60


def _stats(data: bytes) -> dict[str, Any]:
    stats = json.loads(data)
    return {"updated": stats["updated"], "addons": stats["addons"]}


def statistics() -> dict[str, Any]:
    return kept(STATS_URL, "addons/stats.json", SUMMARY_EVERY, _stats)


def avatar(author: str) -> Path:
    file = f"addons/avatars/{author}.png"
    kept(f"{GITHUB}{author}.png?size=168", file, AVATAR_EVERY, bytes)
    return app_data_path(file)


def _count_days(counts: list[dict[str, Any]], last: date, number: int) -> list[dict[str, Any]]:
    days: list[dict[str, Any]] = []
    for ago in reversed(range(number)):
        when = str(last - timedelta(ago))
        found = [addon["days"][when] for addon in counts if when in addon["days"]]
        days.append(_add_up(when, found))
    return days


def _count_weeks(counts: list[dict[str, Any]], last: date, number: int) -> list[dict[str, Any]]:
    return [_add_up(week[-1]["date"], week) for week in batched(_count_days(counts, last, 7 * number), 7)]


def _add_up(when: str, days: Sequence[dict[str, Any]]) -> dict[str, Any]:
    return {
        "date": when,
        "installs": sum(day["installs"] for day in days),
        "updates": sum(day["updates"] for day in days),
    }


def _rank_addons(counts: dict[str, dict[str, Any]], today: date) -> dict[str, int]:
    months = {
        addon_id: sum(day["installs"] for day in _count_days([found], today, 30)) for addon_id, found in counts.items()
    }
    popular = sorted(months, key=months.__getitem__, reverse=True)
    return {addon_id: place for place, addon_id in enumerate(popular, 1) if months[addon_id]}


def _build_row(addon: dict[str, Any], counts: dict[str, Any], place: int, today: date) -> dict[str, Any]:
    # Skip today, it isn't over yet
    trend = _count_days([counts], today - timedelta(1), 14)
    downloads = [day["installs"] + day["updates"] for day in trend]
    return {
        **addon,
        "installs": counts["installs"],
        "updates": counts["updates"],
        "place": place,
        "trend": trend,
        "falling": sum(downloads[7:]) < sum(downloads[:7]),
    }


def author_statistics(author: str, addons: list[dict[str, Any]], stats: dict[str, Any]) -> dict[str, Any]:
    today = date.fromisoformat(stats["updated"][:10])
    unused: dict[str, Any] = {"installs": 0, "updates": 0, "days": {}}
    counts = {addon["id"]: stats["addons"].get(addon["id"], unused) for addon in addons}
    places = _rank_addons(counts, today)
    own = [addon for addon in addons if addon["author"] == author]
    own_counts = [counts[addon["id"]] for addon in own]
    days = _count_days(own_counts, today, 30)
    return {
        "installs": sum(found["installs"] for found in own_counts),
        "updates": sum(found["updates"] for found in own_counts),
        "week": sum(day["installs"] for day in days[-7:]),
        "month": sum(day["installs"] for day in days),
        "addons": [_build_row(addon, counts[addon["id"]], places.get(addon["id"], 0), today) for addon in own],
        "days": days,
        "weeks": _count_weeks(own_counts, today, 13),
    }
