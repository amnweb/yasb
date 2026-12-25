# Clock

`import Yasb`

The time in any time zone and language, and the alarms and timers of the Clock widget.

## TimeZones

Formats the current date and time, and keeps the cities added in the Clock widget. Each `format()` call returns the time
at that moment. To show a running clock, call it from a `Timer`, for example once a second.

### Properties

#### cities : list `read-only`

The added cities. Every TimeZones has the same ones. They are saved in
`%LOCALAPPDATA%\YASB\services\clock\cities.json`.

- `name` : string, such as `Tokyo`.
- `zone` : string, its time zone, such as `Asia/Tokyo`.

#### shownCity : string `read-only`

The name of the city the Clock widget shows on the bar, `""` for your own time.

### Functions

#### format(zone: string, pattern: string, locale: string) : string

Current time in `zone`, formatted with `pattern`, in the language of `locale`.

- `zone`: IANA time zone name, such as `"Europe/Paris"`, `"America/New_York"` or `"Asia/Tokyo"`. `""` or
  `"local"` is your own time zone. Unknown names fall back to your own time zone, and `yasb.log` notes it once.
- `pattern`: Qt date and time format, described in
  [QDateTime::toString()](https://doc.qt.io/qt-6/qdatetime.html#toString). `"HH:mm"` gives `14:05`, `"h:mm AP"`
  gives `2:05 PM`, `"dddd d MMMM yyyy"` gives `Wednesday 26 November 2026`. Text in single quotes is kept as is.
  An empty `pattern` returns `""`.
- `locale`: language and country, such as `"de_DE"` or `"ja_JP"`, for the names of days and months. `""` uses
  Windows' language. `"C"` gives plain English names and digits, useful for dates you parse back into numbers.

#### minutesAhead(zone: string) : int

How many minutes `zone` is ahead of your own time zone, negative when it is behind.

#### findCities(text: string) : list

The cities YASB knows with `text` in their name or time zone, as objects like those in `cities`. `""` gives all of them.

#### addCity(name: string)

Adds a city from `findCities()`.

#### removeCity(name: string)

Deletes an added city.

#### showCity(name: string)

Shows an added city in the Clock widget. `""` shows your own time.

## AlarmClock

Alarms and timers. Every AlarmClock has the same ones, so an alarm you add on one bar is on all of them. They are
saved in `%LOCALAPPDATA%\YASB\services\clock\alarms.json`.

When something rings, the sound plays and `ringing` says what it is. Alarms and timers that should have rung a minute ago
or longer, because the PC was asleep or YASB was closed, are skipped.

### Properties

#### soundFile : string

WAV file to play, as a path or file URL. `""` plays YASB's sound, and so does a file that doesn't exist.

Default: `""`

#### soundSeconds : int

How long the sound repeats, in seconds, unless it is stopped. `0` plays no sound.

Default: `60`

#### soundInterval : int

Milliseconds from one play of the sound to the next, at least 500.

Default: `3000`

#### alarms : list `read-only`

The alarms, by time of day:

- `id` : int, for the functions below.
- `hour` : int, 0 to 23.
- `minute` : int, 0 to 59.
- `days` : list of int, the days it rings, 0 for Monday to 6 for Sunday. Empty for an alarm that rings once.
- `name` : string, `""` without one.
- `on` : bool, `false` when it is turned off. An alarm that rings once turns off after it rang.
- `snoozedUntil` : real, when it rings again after a snooze, in milliseconds since 1970. `0` when it isn't snoozed.

#### ringing : object `read-only`

What is ringing, `undefined` when nothing is. With several AlarmClocks, only the first one has it, so it shows on one bar.
When more than one rings, the next one comes after `stop()` or `snooze()`. It also comes back after YASB restarts, until
then.

- `id` : int, the id of the alarm or timer.
- `kind` : string, `alarm` or `timer`.
- `name` : string, the name of the alarm or timer.
- `at` : real, when it was due, in milliseconds since 1970.
- `duration` : int, the seconds a timer ran.

#### timers : list `read-only`

The timers, the next one to ring first, then the paused ones:

- `id` : int, for the functions below.
- `name` : string, `""` without one.
- `duration` : int, the seconds it was started with.
- `endsAt` : real, when it rings, in milliseconds since 1970. `0` while it is paused.
- `paused` : int, the seconds left while it is paused, `0` while it runs.

#### now : real `read-only`

The current time in milliseconds since 1970. It moves on each second while a timer runs, so `timer.endsAt - clock.now` is
the time left.

### Functions

#### saveAlarm(id: int, hour: int, minute: int, days: list, name: string)

Changes the alarm with that `id`, or adds a new one when `id` is `0`, and turns it on.

#### removeAlarm(id: int)

Deletes an alarm, also when it is snoozed or ringing.

#### turnAlarm(id: int, on: bool)

Turns an alarm on or off, and ends its snooze. Turning it off also stops it when it is ringing.

#### runTimer(seconds: int, name: string)

Starts a new timer. `name` can be `""`.

#### pauseTimer(id: int)

Pauses a timer.

#### resumeTimer(id: int)

Starts a paused timer again.

#### cancelTimer(id: int)

Ends a timer without ringing.

#### stop()

Stops what is ringing.

#### snooze(minutes: int)

Stops what is ringing, and rings it again after `minutes`. For a timer, that is a new timer in `timers`.

## Used by

YASB's own Clock widget, listed in [Widgets](./Widgets).
