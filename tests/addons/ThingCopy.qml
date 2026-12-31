import Yasb.Widgets

// YASB's Thing with its settings; change any value here
Thing {
    settings {
        // The text on the bar, for example "{value}"
        label: "{value} }"
        title: settings.label
        devices: ({
            phone: "a",
            mouse: "b"
        })
        popupFont.pixelSize: 13
        popupIcons {
            pin: "P"
        }
    }
}
