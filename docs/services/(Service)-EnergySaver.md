# Energy saver

`import Yasb`

Whether Windows' energy saver (battery saver before Windows 11 24H2) is on, with a function to switch it. Changes made
in Windows show within a second.

EnergySaver is a singleton: use it by its name, without creating it.

```qml
Button {
    text: EnergySaver.active ? "Energy saver is on" : "Energy saver is off"
    onClicked: EnergySaver.setActive(!EnergySaver.active)
}
```

## EnergySaver

### Properties

#### active : bool `read-only`

`true` while energy saver is on, whether Windows or the user turned it on. From Windows 11 24H2 on, that can also be
while plugged in or without a battery.

### Functions

#### setActive(on: bool)

Turns energy saver on or off. `active` follows about half a second later, and keeps its value when Windows doesn't
allow the change. Turning it off at or below the charge where Windows turns it on by itself keeps it off. Windows 10
only allows it on battery.

EnergySaver has no signals.

## Used by

YASB's own Battery widget, listed in [Widgets](./Widgets).
