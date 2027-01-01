qt_add_library(yasb_qml_addons STATIC)
qt_add_qml_module(yasb_qml_addons
    URI Yasb.Addons
    VERSION 1.0
    DEPENDENCIES
        QtQuick
        TARGET yasb_core
        TARGET yasb_qml_appwindow
        TARGET yasb_qml_common
    QML_FILES
        AddonCard.qml
        AddonCell.qml
        AddonPreview.qml
        AddonsState.qml
        AddonsWindow.qml
        AuthorPage.qml
        BrowsePage.qml
        CardBackground.qml
        CoverTone.qml
        DetailPage.qml
        Glyph.qml
        HelpPage.qml
        HeroImage.qml
        HomeView.qml
        IconLink.qml
        ImageViewer.qml
        InstalledPage.qml
        InstallsChart.qml
        Noise.qml
        OfflinePage.qml
        PopularCard.qml
        PromoCard.qml
        RoundedImage.qml
        SearchPopup.qml
        SettingsPage.qml
    RESOURCES
        noise.png
)
target_link_libraries(yasb_qml_addons PRIVATE Qt6::Quick yasb_core)
