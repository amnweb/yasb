qt_add_library(yasb_qml_appwindow STATIC)
set_source_files_properties(Colors.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(yasb_qml_appwindow
    URI Yasb.AppWindow
    VERSION 1.0
    DEPENDENCIES
        QtQuick
        TARGET yasb_core
    QML_FILES
        Caption.qml
        Colors.qml
        FadeMenu.qml
        Field.qml
        InfoBar.qml
        LinkButton.qml
        MenuBackground.qml
        RailItem.qml
        SettingCard.qml
        TitleBarWindow.qml
)
target_link_libraries(yasb_qml_appwindow PRIVATE Qt6::Quick yasb_core)
