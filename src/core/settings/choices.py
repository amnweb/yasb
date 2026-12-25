"""The widgets, themes and layouts the Settings window offers."""

import shutil
from collections.abc import Iterable

from core.addons import operations
from core.bar.window import USER_LAYOUTS_DIR
from core.setup import LAYOUT_TEMPLATES
from core.theme_files import DEFAULT_THEME, USER_THEMES_DIR
from core.widget_files import USER_WIDGETS_DIR, builtin_manifest, builtin_manifests, manifest_problem, user_widget_file


def user_widgets() -> list[str]:
    names = operations.folder_names(USER_WIDGETS_DIR)
    return [name for name in names if builtin_manifest(name) is None and manifest_problem(name) is None]


def describe_widgets(names: Iterable[str]) -> dict[str, dict[str, str]]:
    found = {name: _describe_widget(name) for name in names}
    own = [name for name in found if builtin_manifest(name) is None]
    titles = [manifest["title"] for manifest in builtin_manifests().values()] + [found[name]["title"] for name in own]
    for name in own:
        title = found[name]["title"]
        if title != name and titles.count(title) > 1:
            found[name]["title"] = f"{title} ({name})"
    return found


def _describe_widget(name: str) -> dict[str, str]:
    # A copy of a built-in widget still counts as built-in
    builtin = builtin_manifest(name)
    if builtin is not None:
        return {"title": builtin["title"], "description": builtin["description"]}
    if not user_widget_file(name).is_file():
        return {"title": name, "description": "Not found in your widgets folder"}
    if problem := manifest_problem(name):
        return {"title": name, "description": problem}
    folder = USER_WIDGETS_DIR / name
    manifest = operations.read_manifest(folder) or {}
    description = manifest.get("description") or (name if "." in name else "Custom widget")
    return {"title": operations.title(folder, manifest), "description": str(description)}


def theme_choices() -> list[dict[str, str]]:
    files = [path.stem for path in USER_THEMES_DIR.glob("*.qml")]
    rows = [{"value": name, "text": name} for name in files if name.casefold() != DEFAULT_THEME and "." not in name]
    for name in operations.folder_names(USER_THEMES_DIR):
        if "." in name:
            folder = USER_THEMES_DIR / name
            rows.append({"value": name, "text": operations.title(folder, operations.read_manifest(folder))})
    titles = [row["text"] for row in rows]
    for row in rows:
        if titles.count(row["text"]) > 1:
            row["text"] = row["value"]
    return [{"value": "", "text": "Default"}, *sorted(rows, key=_by_text)]


def _by_text(row: dict[str, str]) -> str:
    return row["text"].casefold()


def layout_choices() -> list[dict[str, str]]:
    return [{"value": path.stem, "text": path.stem} for path in sorted(LAYOUT_TEMPLATES.glob("*.qml"))]


def copy_layout(name: str) -> None:
    file = USER_LAYOUTS_DIR / f"{name}.qml"
    if not file.exists():
        file.parent.mkdir(exist_ok=True)
        shutil.copyfile(LAYOUT_TEMPLATES / file.name, file)
