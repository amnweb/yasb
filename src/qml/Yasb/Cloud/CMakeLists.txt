qt_add_library(yasb_qml_cloud STATIC)
qt_add_qml_module(yasb_qml_cloud
    URI Yasb.Cloud
    VERSION 1.0
    DEPENDENCIES
        QtQuick
        TARGET yasb_core
        TARGET yasb_qml_appwindow
    QML_FILES
        Account.qml
        BackupsPage.qml
        CloudWindow.qml
        ConnectPage.qml
        SettingsPage.qml
)
target_link_libraries(yasb_qml_cloud PRIVATE Qt6::Quick yasb_core)
