pragma Singleton

import QtQuick

QtObject {
    readonly property bool dark: Application.styleHints.colorScheme === Qt.Dark
    readonly property color secondaryText: dark ? Qt.alpha("#ffffff", 0.7725) : Qt.alpha("#000000", 0.6196)
    readonly property color disabledText: dark ? Qt.alpha("#ffffff", 0.3647) : Qt.alpha("#000000", 0.3608)
    readonly property color tertiaryText: dark ? Qt.alpha("#ffffff", 0.5442) : Qt.alpha("#000000", 0.4458)
    readonly property color layerFill: dark ? Qt.alpha("#3a3a3a", 0.3) : Qt.alpha("#ffffff", 0.5)
    readonly property color cardFill: dark ? Qt.alpha("#ffffff", 0.0512) : Qt.alpha("#ffffff", 0.7)
    readonly property color cardStroke: dark ? Qt.alpha("#000000", 0.1) : Qt.alpha("#000000", 0.0578)
    readonly property color subtleFill: dark ? Qt.alpha("#ffffff", 0.0605) : Qt.alpha("#000000", 0.0373)
    readonly property color subtlePressed: dark ? Qt.alpha("#ffffff", 0.0419) : Qt.alpha("#000000", 0.0241)
    readonly property color cautionText: dark ? "#fce100" : "#9d5d00"
    readonly property color criticalText: dark ? "#ff99a4" : "#c42b1c"
    // An easing curve that starts fast and slows down
    readonly property list<real> decelerate: [0, 0, 0, 1, 1, 1]
}
