import datetime
import shutil
from pathlib import Path

import winrt
from cx_Freeze import Executable, build_exe, setup  # pyright: ignore[reportUnknownVariableType, reportMissingTypeStubs]

from core.qml_typegen import module_files
from core.utils.system import detect_architecture
from settings import APP_ID, BUILD_VERSION, MSI_UPGRADE_CODE, RELEASE_CHANNEL, TOAST_ACTIVATOR_CLSID

if RELEASE_CHANNEL == "stable":
    icon_name, msi_name = "app_icon", BUILD_VERSION
elif RELEASE_CHANNEL.startswith("dev-"):
    icon_name, msi_name = "app_icon_dev", "dev"
else:  # preview and PR builds
    icon_name, msi_name = "app_icon_pre", "preview"
icon_ico = f"assets/images/{icon_name}.ico"
icon_png = f"assets/images/{icon_name}.png"

arch_info = detect_architecture()
if not arch_info:
    raise RuntimeError("Unsupported or undetected architecture. Cannot build MSI package.")

display_arch, msi_arch_suffix = arch_info

hook_dll_name = "YASBTrayHook_arm64.dll" if display_arch == "ARM64" else "YASBTrayHook.dll"
everything_dll_name = "EverythingARM64.dll" if display_arch == "ARM64" else "Everything64.dll"

# pywinrt 4 maps each namespace's projection table from a file beside its module, which a zip cannot hold
winrt_tables = [
    (table.as_posix(), (Path("lib/winrt") / table.relative_to(root)).as_posix())
    for root in map(Path, winrt.__path__)
    for table in root.rglob("_table.pywinrt")
]

# cx_Freeze copies all of Qt that PyQt6 ships, these parts YASB never loads, relative to lib/PyQt6/Qt6
UNUSED_QT_FILES = [
    # Translations, which only a QTranslator reads, and files only Qt's tools read
    "translations",
    "plugins/qmllint",
    "qml/**/designer",
    # Modules outside Qt Quick
    "qml/QtQuick3D",
    "bin/Qt6Quick3D*.dll",
    "bin/Qt6ShaderTools.dll",
    "bin/Qt6SpatialAudio.dll",
    "qml/QtMultimedia",
    "bin/Qt6Multimedia*.dll",
    "qml/QtTextToSpeech",
    "bin/Qt6TextToSpeech.dll",
    "qml/QtTest",
    "bin/Qt6Test.dll",
    "bin/Qt6QuickTest.dll",
    # Controls styles, YASB runs FluentWinUI3, which builds on Fusion and Basic
    "qml/QtQuick/Controls/Imagine",
    "qml/QtQuick/Controls/Material",
    "qml/QtQuick/Controls/Universal",
    "qml/QtQuick/Controls/Windows",
    "qml/QtQuick/Controls/Native",
    "qml/QtQuick/NativeStyle",
    "bin/Qt6QuickControls2Imagine*.dll",
    "bin/Qt6QuickControls2Material*.dll",
    "bin/Qt6QuickControls2Universal*.dll",
    "bin/Qt6QuickControls2Windows*.dll",
    "bin/Qt6QuickNativeStyle.dll",
]


class BuildExe(build_exe):
    def run(self) -> None:
        super().run()
        assert self.build_exe is not None
        qt_dir = Path(self.build_exe, "lib", "PyQt6", "Qt6")
        for pattern in UNUSED_QT_FILES:
            for path in list(qt_dir.glob(pattern)):
                if path.is_dir():
                    shutil.rmtree(path)
                elif path.exists():
                    path.unlink()
        # Generate core/qmltypes for the QML types we register in Python
        for path, text in module_files(Path(self.build_exe, "core", "qmltypes"), source_files=False).items():
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding="utf-8", newline="\n")


build_options = {
    "constants": [f"ARCHITECTURE='{display_arch}'"],
    "silent_level": 1,
    "silent": True,
    "excludes": ["PySide6", "pydoc_data", "email", "tkinter", "PyQt5", "PySide2", "unittest"],
    "bin_excludes": ["Qt6Pdf.dll", "_avif.cp314-win_amd64.pyd"],
    "zip_exclude_packages": ["winrt"],
    "zip_include_packages": ["*"],
    "no_compress": True,
    "zip_filename": "library.zip",
    "build_exe": "dist",
    "include_msvcr": True,
    "includes": [
        "winrt.windows.applicationmodel",
    ],
    "optimize": 1,
    "include_files": [
        (icon_png, "assets/images/app_icon.png"),
        ("assets/images/app_icon_transparent.png", "assets/images/app_icon_transparent.png"),
        ("assets/sound/notification01.wav", "assets/sound/notification01.wav"),
        ("core/qml", "core/qml"),
        (f"core/services/quick_launch/providers/resources/{everything_dll_name}", f"lib/{everything_dll_name}"),
        (f"core/services/systray/hook/{hook_dll_name}", f"lib/{hook_dll_name}"),
        ("core/services/quick_launch/providers/resources/emoji.json", "lib/emoji.json"),
        *winrt_tables,
    ],
}

directory_table = [
    ("ProgramMenuFolder", "TARGETDIR", "."),
    ("MyProgramMenu", "ProgramMenuFolder", "."),
]

msi_data = {
    "Directory": directory_table,
    "ProgId": [
        ("Prog.Id", None, None, "A highly configurable Windows status bar", "IconId", None),
    ],
    "Icon": [
        ("IconId", icon_ico),
    ],
    "Registry": [
        ("AppUserModelId", -1, f"Software\\Classes\\AppUserModelId\\{APP_ID}", "DisplayName", "YASB", "TARGETDIR"),
        (
            "AppUserModelIdIcon",
            -1,
            f"Software\\Classes\\AppUserModelId\\{APP_ID}",
            "IconUri",
            "[TARGETDIR]assets\\images\\app_icon.png",
            "TARGETDIR",
        ),
        # Clicks on YASB's notifications go to this COM class, which Windows starts yasb.exe for when needed
        (
            "AppUserModelIdActivator",
            -1,
            f"Software\\Classes\\AppUserModelId\\{APP_ID}",
            "CustomActivator",
            TOAST_ACTIVATOR_CLSID,
            "TARGETDIR",
        ),
        (
            "ToastActivatorServer",
            -1,
            f"Software\\Classes\\CLSID\\{TOAST_ACTIVATOR_CLSID}\\LocalServer32",
            None,
            '"[TARGETDIR]yasb.exe"',
            "TARGETDIR",
        ),
        ("AddonsUriScheme", -1, "Software\\Classes\\yasb-addons", "", "URL:YASB Addons", "TARGETDIR"),
        ("AddonsUriSchemeFlag", -1, "Software\\Classes\\yasb-addons", "URL Protocol", "", "TARGETDIR"),
        (
            "AddonsUriSchemeCommand",
            -1,
            "Software\\Classes\\yasb-addons\\shell\\open\\command",
            "",
            '"[TARGETDIR]yasb_addons.exe" "%1"',
            "TARGETDIR",
        ),
    ],
}

bdist_msi_options = {
    "data": msi_data,
    "install_icon": icon_ico,
    "upgrade_code": MSI_UPGRADE_CODE,
    "add_to_path": True,
    "dist_dir": "dist/out",
    "initial_target_dir": r"[ProgramFiles64Folder]\YASB",
    "all_users": True,
    "skip_build": True,
    "output_name": f"yasb-{msi_name}-{msi_arch_suffix}.msi",
    "product_name": "YASB Reborn",
    "product_version": BUILD_VERSION,
    "summary_data": {
        "author": "AmN",
        "comments": "A highly configurable Windows status bar",
        "keywords": "windows; statusbar; ricing; customization; topbar; taskbar; yasb",
    },
}

executables = [
    Executable(
        "main.py",
        base="gui",
        icon=icon_ico,
        shortcut_name="YASB",
        shortcut_dir="MyProgramMenu",
        copyright=f"Copyright (C) {datetime.datetime.now().year} AmN",
        target_name="yasb",
        manifest="assets/yasb.manifest",
    ),
    Executable(
        "cli.py",
        base="Console",
        copyright=f"Copyright (C) {datetime.datetime.now().year} AmN",
        target_name="yasbc",
    ),
    Executable(
        "core/cloud/app.py",
        base="gui",
        icon=icon_ico,
        copyright=f"Copyright (C) {datetime.datetime.now().year} AmN",
        target_name="yasb_cloud",
        manifest="assets/yasb.manifest",
    ),
    Executable(
        "core/addons/app.py",
        base="gui",
        icon=icon_ico,
        copyright=f"Copyright (C) {datetime.datetime.now().year} AmN",
        target_name="yasb_addons",
        manifest="assets/yasb.manifest",
    ),
    Executable(
        "core/settings/app.py",
        base="gui",
        icon=icon_ico,
        copyright=f"Copyright (C) {datetime.datetime.now().year} AmN",
        target_name="yasb_settings",
        manifest="assets/yasb.manifest",
    ),
]

setup(
    name="YASB",
    version=BUILD_VERSION,
    author="AmN",
    description="YASB",
    executables=executables,
    cmdclass={"build_exe": BuildExe},
    options={
        "build_exe": build_options,
        "bdist_msi": bdist_msi_options,
    },
)
