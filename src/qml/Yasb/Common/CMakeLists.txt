qt_add_library(yasb_qml_common STATIC)
qt_add_qml_module(yasb_qml_common
    URI Yasb.Common
    VERSION 1.0
    DEPENDENCIES
        QtQuick
        TARGET yasb_core
        TARGET yasb_qml_themes
    QML_FILES
        AboutWindow.qml
        AlertDialog.qml
        BackdropPopup.qml
        DataFolder.qml
        LoadingLine.qml
        MarkdownView.qml
        PopupWindow.qml
        UpdateWindow.qml
)
target_link_libraries(yasb_qml_common PRIVATE Qt6::Quick yasb_core)
