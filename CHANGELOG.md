## 1.0.0

The first stable release. The API is the one of 0.7.0, and from now on it follows semantic versioning: breaking changes come only with 2.0.0.

* Windows, Linux (X11 and Wayland) and macOS 14 or later: monitors, windows, regions and the system picker, audio, pause and resume, and screenshots, as in 0.7.0.
* The deprecated `RecordingOptions.monitorId` stays for all of 1.x and will be removed in 2.0.0. Use `source: MonitorSource(monitorId: ...)`.
* No code changes are needed when upgrading from 0.7.0.
* New README banner showing all three platforms. The README no longer has a roadmap, and its Contributing section asks for test reports from real hardware. Ko-fi support link in the README and in `funding` (shown on pub.dev).

## 0.7.0

macOS support, from macOS 14 (Sonoma). Recording on Windows and Linux works as in 0.6.0.

**macOS**

* Records a monitor, a window or a region of a monitor to MP4 (H.264) at the same frame rates, qualities and resolutions as on Windows and Linux, with pause and resume and an optional cursor. `getMonitors()` and `getWindows()` list them. A covered window is recorded too.
* `SystemPickerSource` records what the user chooses in the system's content picker. It needs no Screen Recording permission. With `reuseSelection: true` the last choice is reused while the app runs.
* Audio: system audio, a microphone, or both mixed into one AAC track, and optionally a separate `.m4a` or `.wav` file. A microphone chosen by id is never replaced by another one: while it is unplugged, silence is recorded.
* Screenshots to PNG, JPEG, WebP or the clipboard (PNG and TIFF).
* `hardwareEncoder: true` uses the hardware H.264 encoder of the Mac (VideoToolbox); `false` uses Apple's software encoder. The hardware encoder takes up to 4K: larger videos are encoded in software, and `RecordingResult.encoder` says so.
* The app needs the Screen Recording permission, and for a microphone `NSMicrophoneUsageDescription` (and the `com.apple.security.device.audio-input` entitlement in a sandboxed app). The README describes the setup.
* Builds with Swift Package Manager and CocoaPods.

**API**

* `hasScreenRecordingPermission()` and `requestScreenRecordingPermission()`: whether the app may record the screen, and asking the user for it. On Windows and Linux they always return `true`.
* New error code `permissionDenied`: the app has no Screen Recording permission (macOS).

**When upgrading from 0.6.x**

* `RecorderErrorCode` has a new value: an exhaustive `switch` over it needs a new case. Custom `DesktopScreenRecorderPlatform` implementations must implement the two permission methods.

## 0.6.1

* New README banner showing Windows and Linux support. No code changes.

## 0.6.0

Linux support, on X11 and Wayland. Recording on Windows works as in 0.5.0.

**Linux**

* Records to MP4 (H.264) at the same frame rates, qualities and resolutions as on Windows, with pause and resume and an optional cursor.
* X11: records a monitor, a window or a region of a monitor. `getMonitors()` and `getWindows()` list them. A covered window is recorded too.
* Wayland: the user chooses the monitor or window in the dialog of the system (`SystemPickerSource`), because an app cannot see the screens and windows there. `getMonitors()`, `getWindows()`, `WindowSource` and sources with a monitor id fail with `unsupportedPlatform`.
* Audio: system audio, a microphone, or both mixed into one AAC track, and optionally a separate `.m4a` or `.wav` file. Works with PipeWire and PulseAudio. A microphone chosen by id is never replaced by another one: while it is unplugged, silence is recorded.
* Screenshots to PNG, JPEG, WebP or the clipboard.
* Needs Ubuntu 24.04 or newer, or another distribution with GStreamer 1.24 and PipeWire 1.0. The README lists the packages to install.
* `hardwareEncoder` is ignored: the software encoder OpenH264 is used.

**API** (new since 0.5.0)

* `getCapabilities()` returns `RecorderCapabilities`: which sources and features work on this system. Use it to decide what to offer to the user.
* `SystemPickerSource` records what the user chooses in the dialog of the system. With `reuseSelection: true`, the last choice is recorded again without asking. Not available on Windows.
* New error code `selectionCancelled`: the user closed that dialog. The state returns to `idle`, not to `error`.

**When upgrading from 0.5.0**

* `CaptureSource` has a new subclass and `RecorderErrorCode` a new value: an exhaustive `switch` over them needs a new case. Custom `DesktopScreenRecorderPlatform` implementations must implement `getCapabilities()`.

**When upgrading from 0.6.0-dev.1**

* No changes are required. On Linux, audio, screenshots and, on X11, windows and regions now work instead of failing with `unsupportedPlatform`.

## 0.6.0-dev.1

A preview of Linux support. It records video only: audio and screenshots will follow in 0.6.0. Recording on Windows works as in 0.5.0.

**Linux (preview)**

* Records to MP4 (H.264) at the same frame rates, qualities and resolutions as on Windows, with pause and resume and an optional cursor.
* X11: records a monitor, chosen with `MonitorSource`.
* Wayland: the user chooses the monitor or window in the dialog of the system (`SystemPickerSource`). `MonitorSource()` and `RegionSource` without a monitor id open it too.
* Needs Ubuntu 24.04 or newer, or another distribution with GStreamer 1.24 and PipeWire 1.0. The README lists the packages to install.
* Not available yet, fails with `unsupportedPlatform`: audio, screenshots, and on X11 windows and regions. `hardwareEncoder` is ignored: the software encoder OpenH264 is used.
* On Wayland, `getMonitors()`, `getWindows()`, `WindowSource` and sources with a monitor id fail with `unsupportedPlatform`, because an app cannot see the screens and windows there.

**API**

* `getCapabilities()` returns `RecorderCapabilities`: which sources and features work on this system. Use it to decide what to offer to the user.
* `SystemPickerSource` records what the user chooses in the dialog of the system. With `reuseSelection: true`, the last choice is recorded again without asking. Not available on Windows.
* New error code `selectionCancelled`: the user closed that dialog. The state returns to `idle`, not to `error`.

**When upgrading**

* `CaptureSource` has a new subclass and `RecorderErrorCode` a new value: an exhaustive `switch` over them needs a new case. Custom `DesktopScreenRecorderPlatform` implementations must implement `getCapabilities()`.

## 0.5.0

Faster, leak-free recording on Windows: lower CPU use with both encoders and a GPU-only hardware path.

**Performance** (1080p, 60 FPS, 15 s recordings on an RTX 3050 laptop; CPU as % of one core)

| | 0.4.0 | 0.5.0 |
|---|---|---|
| Software encoder | ~116% | ~91% |
| Software encoder, scaled to 720p | ~67% | ~53% |
| Hardware encoder (`hardwareEncoder: true`) | ~40% | ~7% |
| Memory while recording, hardware encoder | ~190 MB | ~160 MB |
| OS handles leaked by 200 hardware recordings | ~1900 | none |

* Frames are converted to NV12 (BT.709) on the GPU, so less data is read back for the software encoder. Colors through encoding and decoding stay within 2/255.
* With `hardwareEncoder: true`, frames stay on the GPU from capture to the H.264 encoder (zero copy). This also fixes the leak of about five OS handles per recording with the NVIDIA hardware encoder.
* The hardware path is tested on NVIDIA only. AMD and Intel encoders are used through the same Media Foundation interface; if one cannot be used, the recording falls back to the software encoder.
* `hardwareEncoder` stays `false` by default.

**API**

* `RecordingResult.encoder` (`VideoEncoderInfo`: `isHardware`, `name`) tells which H.264 encoder a recording really used, e.g. hardware `NVIDIA H.264 Encoder MFT` or software `H264 Encoder MFT`. It is also sent with `finishedRecordings`. No changes are required when upgrading.

**Other changes**

* Example app: shows the encoder each recording used.

## 0.4.0

Audio, pause and resume, and screenshots on Windows.

**Audio**

* `RecordingOptions.audio` adds an AAC track (48 kHz stereo) to the MP4. `AudioOptions(systemAudio: true)` records what the default output device plays; `microphone: MicrophoneSource.defaultDevice()` or `MicrophoneSource.device(id)` records a microphone. Both can be on: they are mixed into one track, aligned with the video.
* `getAudioDevices()` lists the microphones (`AudioDevice`: id, name, default flag), the default one first.
* `AudioOptions.separateAudioPath` also saves the same audio track to its own file: `.m4a` (AAC) or `.wav` (16-bit PCM). `RecordingResult.audioPath` returns its path.
* The audio bitrate follows `quality`: 96, 128 or 192 kbit/s.
* When the output device is unplugged, system audio continues from the new default device; silence is recorded in between.
* New error codes: `audioDeviceNotFound` (the microphone does not exist or is disabled) and `audioUnavailable` (there is no output device, or audio capture failed).

**Pause and resume**

* `pauseRecording()` and `resumeRecording()`, with the new `RecordingState.paused`. The paused time is left out of the video and the audio, which continue seamlessly. A paused recording can be stopped directly.
* `pauseRecording()` fails with `notRecording` unless a recording is running; `resumeRecording()` fails with the new `notPaused` unless it is paused.

**Screenshots**

* `takeScreenshot(ScreenshotOptions)` captures a monitor, a window or a region (the same `CaptureSource` as recordings) with `showCursor` and `resolution`, and returns a `Screenshot` (path, width, height).
* `destination`: `ScreenshotDestination.file(path)` or `ScreenshotDestination.clipboard()` (pasted as PNG or as a bitmap).
* `format`: `ImageFormat.png` (default), `jpeg` or `webp`, with `quality` 1–100 for JPEG and WebP. The file extension must match the format, otherwise the new `invalidImageFormat` is thrown. WebP images are limited to 16383 px per side.
* Not available while a recording is running or paused (`alreadyRecording`). A minimized window fails with `captureUnavailable`.

**Other changes**

* `RecordingState` has a new value, `paused`: an exhaustive `switch` over it needs a new case. Custom `DesktopScreenRecorderPlatform` implementations must implement the new methods.
* The first Windows build downloads libwebp 1.5.0 (used for WebP screenshots) with CMake, so it needs network access.
* Example app: audio sources with a separate audio file, a pause/resume button and screenshots to a file or the clipboard.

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
