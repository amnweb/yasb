# Disk

`import Yasb`

Your drives with their space, read and write speed, temperature and health. Updated every `updateInterval`.

All DiskMonitor objects share one reader, so the `updateInterval` set last applies to all of them.

## DiskMonitor

### Properties

#### updateInterval : int

Milliseconds between readings, 1000 to 60000. Temperature and health update once a minute.

Default: `2000`

#### drives : list `read-only`

Your drives, by letter, without network and CD drives. Empty before the first reading.

- `letter` : string, drive letter, such as `"C"`.
- `name` : string, drive name. `""` when it has none.
- `removable` : bool, `true` for USB sticks and memory cards.
- `total` : int, size, in bytes.
- `used` : int, used space, in bytes.
- `free` : int, free space, in bytes.
- `percent` : real, used space, 0 to 100, one decimal.
- `read` : real, read speed, in bytes per second.
- `write` : real, write speed, in bytes per second.
- `model` : string, disk model. `""` when unknown.
- `type` : string, `NVMe`, `SSD`, `HDD`, `USB` or `SD`. `""` when unknown.
- `temperature` : int, temperature, in °C.
- `temperature_limit` : int, temperature the disk warns at, in °C.
- `health` : int, SSD health, 0 to 100. A new SSD has `100`.

`temperature`, `temperature_limit` and `health` are `-1` when the disk doesn't report them.

No functions or signals.

## Used by

YASB's own Disk widget, listed in [Widgets](./Widgets).
