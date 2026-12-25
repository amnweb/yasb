# pyright: reportPrivateUsage=false

from dataclasses import replace
from pathlib import Path

import pytest
from PyQt6.QtGui import QGuiApplication

from core.cloud.models import Access, Account
from core.cloud.ui.cloud import Cloud

MB = 1024 * 1024


@pytest.fixture
def cloud(qapp: QGuiApplication, tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> Cloud:
    monkeypatch.setenv("LOCALAPPDATA", str(tmp_path))
    return Cloud()


def _account(
    used: int = 0,
    limit: int = 0,
    reason: str | None = None,
    backups: int = 0,
    max_backups: int = 0,
    cancelled: bool = False,
) -> Account:
    return Account.from_json(
        {
            "user": {"id": "u", "email": "e@example.com"},
            "subscription": {
                "plan_id": "starter",
                "status": "past_due" if reason else "active",
                "current_period_end": "2027-01-12T12:00:00Z",
                "cancel_at_period_end": cancelled,
            },
            "access": {"can_read": True, "can_write": True, "reason": reason},
            "limits": {"max_storage_bytes": limit, "max_snapshots": max_backups},
            "usage": {"bytes": used, "snapshots": backups},
        }
    )


def test_storage_used_is_the_share_of_the_limit(cloud: Cloud):
    cloud._account = _account(used=5, limit=20)
    assert cloud.storageUsed == 0.25

    cloud._account = _account(used=30, limit=20)
    assert cloud.storageUsed == 1.0

    cloud._account = _account(used=5)
    assert cloud.storageUsed == -1


def test_a_payment_problem_is_named(cloud: Cloud):
    cloud._account = _account(reason="payment_past_due")

    assert cloud.accountProblem == "Payment failed"


def test_only_the_warning_says_when_the_backups_are_deleted(cloud: Cloud):
    cloud._account = replace(_account(), access=Access(can_read=True, read_until="2027-01-08T12:00:00Z"))

    assert cloud.accountPlan == "Subscription ended"
    assert cloud.accountProblem == "Subscription ended · Backups deleted 08 Jan"


def test_nearly_full_storage_is_named(cloud: Cloud):
    cloud._account = _account(used=17 * MB, limit=20 * MB)
    assert cloud.accountProblem == "Storage almost full · 17.0 MB of 20.0 MB"

    cloud._account = _account(used=15 * MB, limit=20 * MB)
    assert cloud.accountProblem == ""


def test_the_panel_shows_when_the_plan_ends_and_the_backup_count(cloud: Cloud):
    cloud._account = _account(used=512 * 1024, limit=20 * MB, backups=12, max_backups=50)
    assert (cloud.accountPlan, cloud.usageText) == (
        "Starter · Active until 12 Jan 2027",
        "512.0 KB of 20.0 MB · 12 of 50 backups",
    )

    cloud._account = _account(used=512 * 1024, limit=20 * MB, backups=1, max_backups=-1, cancelled=True)
    assert (cloud.accountPlan, cloud.usageText) == ("Starter · Ends 12 Jan 2027", "512.0 KB of 20.0 MB · 1 backup")
