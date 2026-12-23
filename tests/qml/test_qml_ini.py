from pathlib import Path

from PyQt6.QtCore import QLibraryInfo, QSettings

from core.qml_ini import HEADER, QML_INI_FILES, write_qml_ini
from settings import QML_IMPORT_PATH, QML_TYPES_PATH


def test_write_qml_ini_overwrites_both_files(tmp_path: Path):
    (tmp_path / ".qmlls.ini").write_text("[General]\nimportPaths=C:/old\n", encoding="utf-8")
    write_qml_ini(tmp_path)

    qt = QLibraryInfo.path(QLibraryInfo.LibraryPath.QmlImportsPath)
    expected = ";".join(Path(path).as_posix() for path in (qt, QML_IMPORT_PATH, QML_TYPES_PATH))
    for name, key in QML_INI_FILES.items():
        assert (tmp_path / name).read_text(encoding="utf-8").startswith(HEADER)
        # Qt reads the whole value back, so the ';' between the folders isn't taken as a comment
        settings = QSettings(str(tmp_path / name), QSettings.Format.IniFormat)
        assert settings.allKeys() == [key]
        assert settings.value(key) == expected
