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
