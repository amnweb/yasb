# OBS

`import Yasb`

OBS Studio's recording, streaming, replay buffer, virtual camera, studio mode, scenes, microphone and desktop audio,
with functions to control them.
Connects to OBS's WebSocket server (obs-websocket 5). While OBS isn't running, YASB retries every 5 seconds and the
data is empty. All ObsStudio objects with the same host, port and password share one connection.

## ObsStudio

### Properties

#### host : string

Host of OBS's WebSocket server.

Default: `"localhost"`

#### port : int

Port of OBS's WebSocket server.

Default: `4455`

#### password : string

Password of OBS's WebSocket server. Empty when its authentication is off.

Default: `""`

#### connected : bool `read-only`

`true` once OBS has accepted the connection.

#### error : string `read-only`

`"OBS refused the password."` when the password is wrong, otherwise `""`.

#### recording : object `read-only`

- `active` : bool, `true` while recording.
- `paused` : bool, `true` while the recording is paused.
- `duration` : int, milliseconds recorded.

#### streaming : object `read-only`

- `active` : bool, `true` while streaming.
- `reconnecting` : bool, `true` while the stream reconnects.
- `duration` : int, milliseconds streamed.
- `congestion` : real, from 0 to 1.
- `skippedFrames` : int, frames skipped.
- `totalFrames` : int, frames sent.

`recording` is read again every second while recording, and `streaming` while streaming.

#### replayBuffer : object `read-only`

- `available` : bool, `true` when the replay buffer is turned on in OBS's settings.
- `active` : bool, `true` while it runs.

#### virtualCam : bool `read-only`

`true` while the virtual camera is on.

#### studioMode : bool `read-only`

`true` while studio mode is on.

#### scene : string `read-only`

Name of the program scene.

#### scenes : list&lt;string&gt; `read-only`

Names of all scenes, in OBS's order.

#### microphone : object `read-only`

The first microphone in OBS's audio settings.

- `name` : string, empty when none is set.
- `muted` : bool, `true` while it is muted in OBS.

#### desktopAudio : object `read-only`

The first desktop audio device in OBS's audio settings, with the same fields as `microphone`.

### Functions

All of them are ignored while `connected` is `false`.

#### toggleRecord()

Starts or stops recording.

#### toggleRecordPause()

Pauses or resumes the recording.

#### toggleStream()

Starts or stops streaming.

#### toggleVirtualCam()

Turns the virtual camera on or off.

#### toggleStudioMode()

Turns studio mode on or off.

#### toggleReplayBuffer()

Starts or stops the replay buffer.

#### saveReplay()

Saves the replay buffer to a file.

#### showScene(name: string)

Makes the scene the program scene.

#### toggleMicrophone()

Mutes or unmutes `microphone` in OBS.

#### toggleDesktopAudio()

Mutes or unmutes `desktopAudio` in OBS.

#### refresh()

Reads `replayBuffer`, `microphone` and `desktopAudio` again. OBS doesn't tell when they change in its settings, so call
it when a popup opens.

### Signals

#### replaySaved(path: string)

A replay was saved to `path`.

## Used by

YASB's own OBS widget, listed in [Widgets](./Widgets).
