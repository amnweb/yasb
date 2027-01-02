pragma ComponentBehavior: Bound

import QtQuick
import Yasb.Themes

Item {
    id: thing

    component PopupIcons: QtObject {
        property string pin
    }

    component Settings: QtObject {
        required property Theme theme

        // The text on the bar, for example "{value}"
        property string label: "{value} }"
        property string title: label
        property var devices: ({
            phone: "a",
            mouse: "b"
        })
        property font font
        property font popupFont
        popupFont.pixelSize: 13
        readonly property PopupIcons popupIcons: PopupIcons {
            pin: "P"
        }
    }

    required property Item bar
}
