qt_add_library(yasb_qml_setup STATIC)
qt_add_qml_module(yasb_qml_setup
    URI Yasb.Setup
    VERSION 1.0
    DEPENDENCIES
        QtQuick
        TARGET yasb_core
        TARGET yasb_qml_appwindow
    QML_FILES
        BarPage.qml
        BehaviorPage.qml
        Choices.qml
        DonePage.qml
        SetupPage.qml
        SetupWindow.qml
        WelcomePage.qml
        WidgetCard.qml
        WidgetsPage.qml
    RESOURCES
        layouts/bar.qml
        layouts/floating.qml
        layouts/islands.qml
        themes/yasb.qml
)
target_link_libraries(yasb_qml_setup PRIVATE Qt6::Quick yasb_core)
