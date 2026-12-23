# Disk

`import Yasb`

Your drives with their space, read and write speed, temperature, health, total written and power-on time.
Updated every `updateInterval`.

All DiskMonitor objects share one reader, so the `updateInterval` set last applies to all of them.

## DiskMonitor

### Properties

#### updateInterval : int

Milliseconds between readings, 1000 to 60000. Temperature, health, total written and power-on time
update once a minute.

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
- `written` : int, all the disk has written so far, in bytes. Only for NVMe and SATA disks.
- `power_on` : int, how long the disk has been on, in hours. Only for NVMe and SATA disks.

`temperature`, `temperature_limit`, `health`, `written` and `power_on` are `-1` when unknown.

No functions or signals.

## Used by

YASB's own Disk widget, listed in [Widgets](./Widgets).
