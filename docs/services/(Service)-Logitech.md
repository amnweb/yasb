# Logitech

`import Yasb`

Battery level and charging state of your Logitech devices, connected by a receiver, by Bluetooth or by USB, with a
function to read them now. Updates when a battery changes, and when a device connects or disconnects. All
LogitechMonitor objects share one connection to the devices, which stays open while at least one exists.

A device that is off or asleep when YASB starts is listed once it wakes. Some headsets and older devices are not
listed.

## LogitechMonitor

### Properties

#### devices : list `read-only`

Devices with a battery, online first, then by name. See [Row fields](#row-fields).

#### loading : bool `read-only`

`true` while `refresh()` reads the devices.

### Functions

#### refresh()

Reads the battery of every online device now. Ignored while `loading` is `true`.

### Row fields

Fields of each row in `devices`, as `required property` in a delegate. Online devices first, then by name. Rows
update in place.

#### id : string

Device id. Changes when the device switches to another connection.

#### name : string

Device name, such as `"Wireless Mouse MX Master 3"`.

#### kind : string

Device type: `mouse`, `keyboard`, `numpad`, `touchpad`, `trackball`, `presenter`, `remote`, `headset`, `speaker`,
`microphone`, `webcam`, `gamepad`, `joystick`, `steering wheel`, `dock` or `receiver`. `""` when unknown.

#### connection : string

How the device is connected: `receiver`, `bluetooth` or `usb`.

#### online : bool

`false` when the device is off, asleep or out of range. The other fields then keep the last reading.

#### percent : int

Battery level, 0 to 100. `-1` when the device reports only a `level`, or can't measure while it charges.

#### level : string

Battery level in words: `critical`, `low`, `good` or `full`. `""` when the device can't measure while it charges.

#### charging : bool

`true` while charging.

#### full : bool

`true` when fully charged and still on power.

#### voltage : int

Battery voltage, in mV. `-1` when the device doesn't report it.

#### source : string

What the device reports: `percent` for an exact percentage, `steps` for a few fixed percentages, such as 100, 50 and
20, `voltage` for a voltage that `percent` is estimated from, or `level` for only a `level`. `""` before the first
reading.

`devices` also has `count`, the number of devices.

## Used by

YASB's own Logitech widget, listed in [Widgets](./Widgets).
