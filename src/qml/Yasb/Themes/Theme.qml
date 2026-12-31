import QtQuick

// The colors, fonts and shapes of the bar and its widgets. Theme files are based on Theme and only set the values they
// change, for example colors.accent, menu.radius or popup.font.family. Fonts are Qt fonts, so any property can be set,
// including variableAxes.
QtObject {
    id: theme

    readonly property bool dark: Application.styleHints.colorScheme === Qt.ColorScheme.Dark
    // The system colors, for example the accent color
    readonly property SystemPalette system: SystemPalette {}

    component Colors: QtObject {
        // Text colors, from the most to the least prominent
        property color text
        property color textSecondary
        property color textTertiary
        property color textDisabled
        // Text and icons on a background with the accent color
        property color textOnAccent
        // The background of the bar and popups
        property color background
        // A slightly darker background for areas inside them
        property color backgroundSecondary
        // Background and border of boxes that group content
        property color card
        property color cardBorder
        // The border of the bar, popups and menus
        property color border
        // Lines between the sections of a popup, for example below the header
        property color divider
        // Overlay colors for hovered, pressed and selected items
        property color hover
        property color pressed
        property color selected
        // Buttons: normal, hovered and pressed background, and the border
        property color control
        property color controlHover
        property color controlPressed
        property color controlBorder
        // Dims the content of a popup while something is open on top of it, for example a group
        property color smoke
        property color accent
        property color success
        property color warning
        property color critical
    }

    component Bar: QtObject {
        property color background
        property color border
        // Font of the text on the bar
        property font font
        // Font of the icons on the bar and in popups. The size on the bar is set with iconSize of each widget.
        property font iconFont
    }

    component Popup: QtObject {
        property color background
        property color border
        property real radius
        // Distance between the bar and the popup
        property real gap
        // In milliseconds
        property int openDuration
        property int closeDuration
        // Only the family is used, because every widget sets its own sizes and weights
        property font font
        // Font of the icons in popups. The sizes are set by each widget.
        property font iconFont
    }

    // Context menus
    component Menu: QtObject {
        property color background
        property color border
        property real radius
        property font font
        // Duration of the fade-in animation in milliseconds
        property int openDuration
    }

    readonly property Colors colors: Colors {
        text: theme.dark ? "#FFFFFF" : Qt.alpha("#000000", 0.894)
        textSecondary: theme.dark ? Qt.alpha("#FFFFFF", 0.773) : Qt.alpha("#000000", 0.62)
        textTertiary: theme.dark ? Qt.alpha("#FFFFFF", 0.53) : Qt.alpha("#000000", 0.447)
        textDisabled: theme.dark ? Qt.alpha("#FFFFFF", 0.365) : Qt.alpha("#000000", 0.36)
        textOnAccent: theme.dark ? "#000000" : "#FFFFFF"
        background: theme.dark ? "#202020" : "#F3F3F3"
        backgroundSecondary: theme.dark ? Qt.alpha("#000000", 0.1) : Qt.alpha("#000000", 0.024)
        card: theme.dark ? Qt.alpha("#FFFFFF", 0.05) : Qt.alpha("#FFFFFF", 0.7)
        cardBorder: theme.dark ? Qt.alpha("#000000", 0.1) : Qt.alpha("#000000", 0.06)
        border: theme.dark ? "#3A3A3A" : "#D9D9D9"
        divider: theme.dark ? Qt.alpha("#FFFFFF", 0.08) : Qt.alpha("#000000", 0.06)
        hover: theme.dark ? Qt.alpha("#FFFFFF", 0.06) : Qt.alpha("#000000", 0.035)
        pressed: theme.dark ? Qt.alpha("#FFFFFF", 0.04) : Qt.alpha("#000000", 0.024)
        selected: theme.dark ? Qt.alpha("#FFFFFF", 0.06) : Qt.alpha("#000000", 0.035)
        control: theme.dark ? Qt.alpha("#FFFFFF", 0.06) : Qt.alpha("#FFFFFF", 0.7)
        controlHover: theme.dark ? Qt.alpha("#FFFFFF", 0.08) : Qt.alpha("#F9F9F9", 0.5)
        controlPressed: theme.dark ? Qt.alpha("#FFFFFF", 0.03) : Qt.alpha("#F9F9F9", 0.3)
        controlBorder: theme.dark ? Qt.alpha("#FFFFFF", 0.07) : Qt.alpha("#000000", 0.06)
        smoke: Qt.alpha("#000000", 0.3)
        // The accent color from Windows
        accent: theme.system.accent
        success: theme.dark ? "#6CCB5F" : "#0F7B0F"
        warning: theme.dark ? "#FCE100" : "#9D5D00"
        critical: theme.dark ? "#FF6464" : "#C42B1C"
    }

    // Every font property is set separately, so that a theme file can change one of them and keep the others
    readonly property Bar bar: Bar {
        background: Qt.alpha(theme.colors.background, 0.85)
        border: theme.colors.border
        font.family: "Segoe UI"
        font.pixelSize: 13
        iconFont.family: "Segoe Fluent Icons"
        iconFont.pixelSize: 16
    }

    readonly property Popup popup: Popup {
        background: Qt.alpha(theme.colors.background, 0.85)
        border: theme.colors.border
        radius: 8
        gap: 8
        openDuration: 180
        closeDuration: 140
        font.family: "Segoe UI"
        iconFont.family: "Segoe Fluent Icons"
    }

    readonly property Menu menu: Menu {
        background: theme.dark ? "#2C2C2C" : "#F9F9F9"
        border: theme.colors.border
        radius: 8
        font.family: "Segoe UI"
        font.pixelSize: 13
        openDuration: 150
    }
}
