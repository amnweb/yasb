# Battery

`import Yasb`

Battery charge, charging state and time left, plus rate, voltage, capacity, temperature, cycle count and health
where the battery reports them. Also Windows' energy saver (battery saver before Windows 11 24H2), with a function
to switch it. Updated every `updateInterval`.

[BatteryHistory](#batteryhistory) has the charge over the last hours or days and what used it, as in Windows Settings.

## BatteryMonitor

### Properties

#### updateInterval : int

Milliseconds between readings, 1000 to 60000.

Default: `5000`

#### available : bool `read-only`

`true` when the PC has a battery. Without one, `data` holds zeros and nulls.

#### energySaver : bool `read-only`

`true` while energy saver is on, whether Windows or the user turned it on. From Windows 11 24H2 on, that can also be
while plugged in or without a battery.

#### data : object `read-only`

- `percent` : int, charge, 0 to 100.
- `charging` : bool, `true` while charging.
- `pluggedIn` : bool, `true` while on power.
- `timeRemaining` : int, time left in seconds. `-1` when Windows has no estimate. `-2` when there is no estimate
  and the PC is on power.
- `timeUnknown` : bool, `true` when `timeRemaining` is `-1`.
- `timeUnlimited` : bool, `true` when `timeRemaining` is `-2`.
- `timeText` : string, time left as `H:MM:SS`, such as `"1:42:10"`. `""` without an estimate.
- `timeNatural` : string, time left in words. `""` without an estimate.
- `rate` : real, charge or discharge rate, in W.
- `voltage` : real, voltage, in V.
- `capacity` : int, current capacity, as the battery reports it.
- `fullCapacity` : int, capacity when full, same unit.
- `designedCapacity` : int, capacity when new, same unit.
- `temperature` : real, temperature in °C, one decimal.
- `cycleCount` : int, number of charge cycles.
- `health` : real, `fullCapacity` as a percent of `designedCapacity`, one decimal.
- `chemistry` : string, battery chemistry, as the battery reports it.

Keys from `rate` down are `null` when the battery doesn't report them.

### Functions

#### refresh()

Reads the battery now.

#### setEnergySaver(on: bool)

Turns energy saver on or off. `energySaver` follows about half a second later, and keeps its value when Windows
doesn't allow the change. Turning it off at or below the charge where Windows turns it on by itself keeps it off.
Windows 10 only allows it on battery.

## BatteryHistory

Windows' own record of the battery, up to 7 days back. Read in the background when the object is created, when `hours`
or `includePluggedIn` changes and on `refresh()`, not by itself after that. Create it where it's shown, such as in a
popup's content. Reading a week takes about a second the first time. After that, what was read last shows at once, until
the new values replace it:

```qml
BatteryHistory {
    id: history
    hours: 24
}

Repeater {
    model: history.apps

    Row {
        required property var modelData

        Image {
            source: modelData.icon.replace(/\/\d+$/, "/" + history.iconRevision)
            sourceSize: Qt.size(16, 16)
        }
        Text {
            text: `${modelData.name} ${modelData.percent}%`
        }
    }
}
```

### Properties

#### hours : int

How far back to read, 1 to 168.

Default: `24`

#### includePluggedIn : bool

`true` makes `apps` also count the energy used while the PC was plugged in. `false` counts only what was used on
battery, as Windows Settings does. `levels` is the same either way.

Default: `false`

#### levels : list&lt;object&gt; `read-only`

The charge each time Windows recorded it, oldest first. While the PC runs that is at least once an hour, and when it's
plugged in, unplugged, or goes to standby and back. The first can be a little older than `hours`.

- `stamp` : int, when it was recorded, in milliseconds since 1970.
- `percent` : int, charge, 0 to 100.
- `pluggedIn` : bool, `true` while on power.
- `state` : string, what the PC did from then until the next one: `active`, `standby` (screen off, still connected) or
  `off` (off, asleep or hibernating).

#### apps : list&lt;object&gt; `read-only`

The apps that used energy, the biggest first. Empty when the PC was plugged in all the time, unless `includePluggedIn`
is `true`.

- `name` : string, app name, or its file name when it has none.
- `percent` : real, share of the energy all apps used, one decimal. Apps that would show as `0.0` are left out.
- `icon` : string, image URL of the icon, `""` when there is none. It ends with `/` and a number. Replace that number
  with `iconRevision`, as in the example, so the icon reloads once it's ready.

#### iconRevision : int `read-only`

Increases as icons finish loading. See `icon` in `apps`.

#### loading : bool `read-only`

`true` while reading, also while `levels` and `apps` still show the values read before. `levels` usually arrives first.

#### error : string `read-only`

`"Could not read the battery history."` when the last reading failed, otherwise `""`.

### Functions

#### refresh()

Reads again. Ignored while `loading`.

## Used by

BatteryMonitor: YASB's own Battery widget, listed in [Widgets](./Widgets). No YASB widget uses BatteryHistory.
