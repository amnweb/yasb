import QtQuick
import Yasb.Themes

// Your theme with all colors, fonts and shapes of the bar, widgets, popups and menus. All values are set to the
// defaults of YASB. The bar is updated when you save this file. In a value such as "dark ? A : B", A is used in dark
// mode and B in light mode. Fonts are Qt fonts, so you can set any property such as weight or letterSpacing.
Theme {
    colors {
        // Text colors, from the most to the least prominent
        text: dark ? "#FFFFFF" : Qt.alpha("#000000", 0.894)
        textSecondary: dark ? Qt.alpha("#FFFFFF", 0.773) : Qt.alpha("#000000", 0.62)
        textTertiary: dark ? Qt.alpha("#FFFFFF", 0.53) : Qt.alpha("#000000", 0.447)
        textDisabled: dark ? Qt.alpha("#FFFFFF", 0.365) : Qt.alpha("#000000", 0.36)
        // Text and icons on a background with the accent color
        textOnAccent: dark ? "#000000" : "#FFFFFF"
        // The background of the bar and popups, and a slightly darker one for areas inside them
        background: dark ? "#202020" : "#F3F3F3"
        backgroundSecondary: dark ? Qt.alpha("#000000", 0.1) : Qt.alpha("#000000", 0.024)
        // Background and border of boxes that group content
        card: dark ? Qt.alpha("#FFFFFF", 0.05) : Qt.alpha("#FFFFFF", 0.7)
        cardBorder: dark ? Qt.alpha("#000000", 0.1) : Qt.alpha("#000000", 0.06)
        // The border of the bar, popups and menus, and lines between the sections of a popup
        border: dark ? "#3A3A3A" : "#D9D9D9"
        divider: dark ? Qt.alpha("#FFFFFF", 0.08) : Qt.alpha("#000000", 0.06)
        // Overlay colors for hovered, pressed and selected items
        hover: dark ? Qt.alpha("#FFFFFF", 0.06) : Qt.alpha("#000000", 0.035)
        pressed: dark ? Qt.alpha("#FFFFFF", 0.04) : Qt.alpha("#000000", 0.024)
        selected: dark ? Qt.alpha("#FFFFFF", 0.06) : Qt.alpha("#000000", 0.035)
        // Buttons: normal, hovered and pressed background, and the border
        control: dark ? Qt.alpha("#FFFFFF", 0.06) : Qt.alpha("#FFFFFF", 0.7)
        controlHover: dark ? Qt.alpha("#FFFFFF", 0.08) : Qt.alpha("#F9F9F9", 0.5)
        controlPressed: dark ? Qt.alpha("#FFFFFF", 0.03) : Qt.alpha("#F9F9F9", 0.3)
        controlBorder: dark ? Qt.alpha("#FFFFFF", 0.07) : Qt.alpha("#000000", 0.06)
        smoke: Qt.alpha("#000000", 0.3)
        // The accent color from Windows. Replace it with a color such as "#4CC2FF" to use your own.
        accent: system.accent
        success: dark ? "#6CCB5F" : "#0F7B0F"
        warning: dark ? "#FCE100" : "#9D5D00"
        critical: dark ? "#FF6464" : "#C42B1C"
    }

    bar {
        background: Qt.alpha(colors.background, 0.85)
        border: colors.border
        // Font of the text on the bar
        font.family: "Segoe UI"
        font.pixelSize: 13
        // Font of the icons on the bar
        iconFont.family: "Segoe Fluent Icons"
        iconFont.pixelSize: 16
    }

    popup {
        background: Qt.alpha(colors.background, 0.85)
        border: colors.border
        radius: 8
        // Distance between the bar and the popup
        gap: 8
        // In milliseconds
        openDuration: 180
        closeDuration: 140
        font.family: "Segoe UI"
        // Font of the icons in popups
        iconFont.family: "Segoe Fluent Icons"
    }

    // Context menus
    menu {
        background: dark ? "#2C2C2C" : "#F9F9F9"
        border: colors.border
        radius: 8
        font.family: "Segoe UI"
        font.pixelSize: 13
        // Duration of the fade-in animation in milliseconds
        openDuration: 150
    }
}
