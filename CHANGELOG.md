## 0.3.0

Window and region capture and a resolution limit on Windows.

* `RecordingOptions.source` chooses what to record: `MonitorSource` (a monitor, the primary one by default), `WindowSource` (a top-level window) or `RegionSource` (a rectangle of a monitor, in physical pixels from its top-left corner).
* `getWindows()` lists the windows that can be recorded (`DesktopWindow`: id, title, process name, position, size, minimized flag), like Alt+Tab does.
* A recorded window keeps the video size it had at the start: when the window is resized, its content is scaled to fit, with black bars. A minimized window repeats its last frame.
* `resolution` (`VideoResolution.original`, `p720`, `p1080`, `p1440`, `p2160`; default `original`) scales the video down on the GPU, keeping the aspect ratio and never scaling up. 1080p60 scaled to 720p uses about half the CPU of the original size with the software encoder.
* When the recorded window is closed or the monitor is disconnected, the recording now finishes normally: the file is saved, the state goes to `idle` and the result has `endReason: RecordingEndReason.sourceClosed`. Previously a disconnected monitor ended the recording with an error.
* `finishedRecordings` streams every saved recording, whether it was stopped with `stopRecording()` or finished because its source was closed. `RecordingResult.endReason` tells which.
* New error codes: `windowNotFound` (the window does not exist or cannot be captured) and `invalidRegion` (the region is empty or does not fit inside its monitor).
* `RecordingOptions.monitorId` is deprecated; use `source: MonitorSource(monitorId: ...)`. It keeps working until 1.0.
* Example app: monitor, window or region source and a resolution selector.

## 0.2.1+1

* Fix the README banner on pub.dev: it is now loaded from GitHub, because the image is not part of the published package. No code changes.

## 0.2.1

* Reworked README: quick start, a table of recording options, platform support, an architecture overview, known limitations and the roadmap. No code changes.

## 0.2.0

Monitor selection and recording options on Windows.

**Breaking:** `startRecording` takes a `RecordingOptions` object instead of named parameters, and `DesktopScreenRecorder.supportedFps` moved to `RecordingOptions.supportedFps`:

```dart
// 0.1.0
await recorder.startRecording(outputPath: path, fps: 30);
// 0.2.0
await recorder.startRecording(RecordingOptions(outputPath: path, fps: 30));
```

* `getMonitors()` lists the connected monitors (`Monitor`: id, name, position, size in physical pixels, primary flag). Pass `RecordingOptions.monitorId` to record a specific monitor; `null` records the primary one, as before. An unknown or disconnected monitor fails with the new `RecorderErrorCode.monitorNotFound`.
* `showCursor` (default `true`) controls whether the mouse cursor is recorded. Requires Windows 10 version 2004 or later; ignored on older versions.
* `showBorder` (default `true`): set it to `false` to hide the yellow capture border. Windows 11 only; ignored elsewhere.
* `quality` (`VideoQuality.low`, `medium`, `high`; default `medium`) sets the bitrate: about 5, 9 and 16 Mbit/s at 1080p30. `medium` matches 0.1.0.
* `hardwareEncoder` (default `false`) tries the GPU's H.264 encoder first and falls back to software. It uses about 2.5 times less CPU (1080p60: ~40% instead of ~100% of one core), but the NVIDIA driver leaks about 5 OS handles per recording, so it is off by default.
* Example app: monitor, quality, cursor, border and hardware encoder controls.

## 0.1.0

First working release: screen recording on Windows.

* Record the primary monitor to an MP4 (H.264) file with Windows Graphics Capture and Media Foundation. No FFmpeg or bundled binaries.
* `DesktopScreenRecorder.startRecording(outputPath:, fps:)` and `stopRecording()`, which returns a `RecordingResult` (path, duration, width, height) once the file is finalized.
* Frame rates 15, 24, 30 and 60 FPS with a constant frame rate. The video length matches real time, even when the screen does not change.
* Recording state via `getState()` and the `states` stream (`idle`, `starting`, `recording`, `stopping`, `error`).
* Typed errors: `RecorderException` with `RecorderErrorCode`.
* Capture and encoding run on background threads and never block the Flutter UI.
* Example app with start/stop controls and FPS selection.

Requirements and limitations:

* Windows 10 version 1903 or later. macOS and Linux are not supported yet.
* Primary monitor only, no audio.
* Uses the software H.264 encoder (roughly 1–1.5 CPU cores at 1080p60). A hardware encoder option is planned.

**Breaking:** removed the template `getPlatformVersion()` method.

## 0.0.1

* Initial plugin skeleton without recording functionality.
