from types import SimpleNamespace

import pytest

from core.utils.win32 import utils


def install(monkeypatch: pytest.MonkeyPatch, *packages: SimpleNamespace) -> None:
    def find_packages(_user: str, _family: str) -> list[SimpleNamespace]:
        return list(packages)

    manager = SimpleNamespace(find_packages_for_user=find_packages)
    monkeypatch.setattr(utils, "PackageManager", lambda: manager)


@pytest.mark.parametrize(
    ("package_name", "app_names", "expected"),
    [
        ("Package", ["Only app"], ("Only app", "Only app!id")),
        # ChatGPT's package also has an app called Skydive
        ("ChatGPT", ["Skydive", "ChatGPT"], ("ChatGPT", "ChatGPT!id")),
        # No app stands for the whole package
        ("Feature Pack", ["Get Started", "Windows Backup"], ("Feature Pack", None)),
        ("Lock Screen", [], ("Lock Screen", None)),
    ],
)
def test_a_package_gives_the_app_that_stands_for_it(
    monkeypatch: pytest.MonkeyPatch, package_name: str, app_names: list[str], expected: tuple[str, str | None]
):
    entries = [
        SimpleNamespace(app_user_model_id=f"{name}!id", display_info=SimpleNamespace(display_name=name))
        for name in app_names
    ]
    install(monkeypatch, SimpleNamespace(display_name=package_name, get_app_list_entries=lambda: entries))
    assert utils.get_package_app("family") == expected


def test_an_uninstalled_package_has_no_app(monkeypatch: pytest.MonkeyPatch):
    install(monkeypatch)
    assert utils.get_package_app("family") == (None, None)
