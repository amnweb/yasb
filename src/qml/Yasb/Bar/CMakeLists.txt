qt_add_library(yasb_qml_bar STATIC)
qt_add_qml_module(yasb_qml_bar
    URI Yasb.Bar
    VERSION 1.0
    DEPENDENCIES
        QtQuick
        TARGET yasb_core
        TARGET yasb_qml_themes
    QML_FILES
        Bar.qml
        BarBase.qml
        BarMenu.qml
        IslandBar.qml
        WidgetSlot.qml
)
target_link_libraries(yasb_qml_bar PRIVATE Qt6::Quick yasb_core)
