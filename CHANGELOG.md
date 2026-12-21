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
