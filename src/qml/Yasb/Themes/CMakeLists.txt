qt_add_library(yasb_qml_themes STATIC)
qt_add_qml_module(yasb_qml_themes
    URI Yasb.Themes
    VERSION 1.0
    DEPENDENCIES
        QtQuick
        TARGET yasb_core
    QML_FILES
        Theme.qml
)
target_link_libraries(yasb_qml_themes PRIVATE Qt6::Quick yasb_core)
