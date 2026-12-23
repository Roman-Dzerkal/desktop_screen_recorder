<div align="center">

# 🎬 Desktop Screen Recorder

**Native screen recording for Flutter desktop apps.**  
Capture a Windows or Linux display, configure your recording, and save an MP4 — without bundling FFmpeg.

[![pub.dev](https://img.shields.io/pub/v/desktop_screen_recorder?label=pub.dev&logo=dart&labelColor=263238)](https://pub.dev/packages/desktop_screen_recorder)
[![pub points](https://img.shields.io/pub/points/desktop_screen_recorder?label=pub%20points&labelColor=263238)](https://pub.dev/packages/desktop_screen_recorder/score)
[![likes](https://img.shields.io/pub/likes/desktop_screen_recorder?label=likes&labelColor=263238)](https://pub.dev/packages/desktop_screen_recorder/score)
[![Windows](https://img.shields.io/badge/Windows-supported-0078D4?logo=windows&logoColor=white)](#platform-support)
[![Linux](https://img.shields.io/badge/Linux-supported-FCC624?logo=linux&logoColor=black)](#platform-support)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Contributions welcome](https://img.shields.io/badge/Contributions-welcome-2ea44f)](#contributing)

<br>

<img src="https://raw.githubusercontent.com/Roman-Dzerkal/desktop_screen_recorder/main/doc/banner.png" width="100%" alt="Desktop Screen Recorder — Flutter package for native Windows and Linux screen recording">

<sub>Windows and Linux today · macOS on the roadmap</sub>

</div>

---

## At a Glance

| 🖥️ Display capture | 🎞️ Video output | 🔊 Audio | 📸 Screenshots | 🎛️ Recording controls |
|:---:|:---:|:---:|:---:|:---:|
| Monitor, window or region | MP4 / H.264, software or opt-in hardware | System audio and microphone, optional separate file | PNG, JPEG, WebP or clipboard | FPS, quality, resolution, cursor, border, pause |

**Built on Windows Graphics Capture, Direct3D 11, and Media Foundation; on Linux, on X11, PipeWire, and GStreamer.** No FFmpeg executable or bundled encoder binaries required.

> [!IMPORTANT]
> **v0.6.0 supports Windows and Linux** (X11 and Wayland). macOS is planned. See [what works on each platform](#features-by-platform).

## Contents

- [See It in Action](#see-it-in-action)
- [Why Desktop Screen Recorder?](#why-desktop-screen-recorder)
- [Quick Start](#quick-start)
- [Recording Options](#recording-options)
- [Platform Support](#platform-support)
- [How It Works](#how-it-works)
- [Known Limitations](#known-limitations)
- [Migration](#migration)
- [Roadmap](#roadmap)
- [Development & Testing](#development--testing)
- [Contributing](#contributing)

---

## See It in Action

The [Flutter example application](example/) lets you pick a monitor, a window or a region, configure quality, resolution and encoding, record system audio and a microphone, pause and resume, and take screenshots to a file or the clipboard.

<!-- Add a real capture of the example app here when available.
<div align="center">
  <img src="https://raw.githubusercontent.com/Roman-Dzerkal/desktop_screen_recorder/main/doc/demo.webp" width="850" alt="Desktop Screen Recorder Flutter example recording a Windows display">
  <br><sub>Live Windows recording demo — captured from the example application.</sub>
</div>
-->

**Want to try it now?** Run:

```bash
cd example
flutter run -d windows   # or: -d linux
```

*A real demo GIF/video will be added here. No simulated recording footage is presented as a working demo.*

---

## Why Desktop Screen Recorder?

- **Native capture.** Uses Windows Graphics Capture and Direct3D 11 on Windows, X11 or PipeWire on Linux, rather than a command-line screen recorder.
- **Pick what to record.** A whole monitor, a single window from `getWindows()`, or a region of a monitor. Closing a recorded window finishes the recording and keeps the file.
- **Control the output.** Record H.264 video in MP4 at **15, 24, 30, or 60 FPS**, with three quality presets.
- **Limit the output size.** Scale 4K down to 1080p or 720p with `resolution`.
- **Choose your encoder.** Software encoding by default, with optional hardware H.264 encoding and software fallback on Windows.
- **Customize the capture.** Include or hide the cursor and request capture-border removal on supported Windows versions.
- **Record audio.** System audio, a microphone, or both mixed into one AAC track in sync with the video, and optionally the same track as a separate `.m4a` or `.wav` file.
- **Pause and resume.** The paused time is left out of the file; video and audio continue seamlessly.
- **Take screenshots.** Capture a monitor, a window or a region to PNG, JPEG or WebP, or straight to the clipboard.
- **Flutter-friendly lifecycle.** Start and stop from Dart, observe recording states, and handle typed errors.

Platforms differ in a few points: see [Features by platform](#features-by-platform).

---

## Quick Start

### 1. Install

```bash
flutter pub add desktop_screen_recorder
```

On Linux, install these packages too (names for Ubuntu 24.04+ and Debian):

```bash
# To build the app
sudo apt install libgtk-3-dev libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev

# To run it, also on the computers of your users
sudo apt install gstreamer1.0-plugins-base gstreamer1.0-plugins-good \
  gstreamer1.0-plugins-bad gstreamer1.0-pipewire
```

### 2. Record a monitor

```dart
import 'package:desktop_screen_recorder/desktop_screen_recorder.dart';

Future<void> recordScreen() async {
  final recorder = DesktopScreenRecorder();

  // Listen for idle, starting, recording, paused, stopping, and error states.
  final subscription = recorder.states.listen((state) {
    print('Recorder state: $state');
  });

  try {
    final monitors = await recorder.getMonitors();

    await recorder.startRecording(
      RecordingOptions(
        outputPath: r'C:\Videos\recording.mp4',
        source: MonitorSource(monitorId: monitors.first.id),
        fps: 30,
        quality: VideoQuality.high,
        resolution: VideoResolution.p1080,
        showCursor: true,
        showBorder: true,
        hardwareEncoder: false,
        audio: const AudioOptions(systemAudio: true),
      ),
    );

    // Later, when you want to finish recording:
    final result = await recorder.stopRecording();
    print('Saved to ${result.path}');
    print('Duration: ${result.duration}');
    print('Resolution: ${result.width}x${result.height}');
  } on RecorderException catch (error) {
    print('Recording failed: ${error.code}');
  } finally {
    await subscription.cancel();
  }
}
```

> `outputPath` must point to a writable destination. The example above assumes `C:\Videos` already exists. In a real application, choose an appropriate output directory.

> **On Linux,** use a path such as `/home/me/Videos/recording.mp4`. In a Wayland session, leave out `getMonitors()` and use the [system dialog](#system-dialog-linux-wayland).

`stopRecording()` returns after the MP4 has been finalized, with the file path, duration, dimensions, and the H.264 encoder that was used (`result.encoder`).

---

## Recording Options

| Option | Purpose | Values / behavior |
|---|---|---|
| `outputPath` | Destination MP4 file | Writable file path |
| `source` | What to record | `MonitorSource(monitorId:)` (default: primary monitor), `WindowSource(windowId)`, `RegionSource(monitorId:, x:, y:, width:, height:)`, `SystemPickerSource(reuseSelection:)` (Linux, Wayland) |
| `fps` | Output frame rate | `15`, `24`, `30`, `60` |
| `quality` | Video bitrate preset | `VideoQuality.low`, `.medium` (default), `.high` |
| `resolution` | Maximum video size | `VideoResolution.original` (default), `.p720`, `.p1080`, `.p1440`, `.p2160`; keeps aspect ratio, never upscales |
| `showCursor` | Include mouse pointer | `true` / `false`; on Windows needs Windows 10 2004+ |
| `showBorder` | Show Windows capture border | `true` / `false`; hiding supported on Windows 11; no effect on Linux |
| `hardwareEncoder` | Request hardware H.264 | `false` by default; uses the GPU's H.264 encoder, falls back to software; `RecordingResult.encoder` tells which was used; ignored on Linux |
| `audio` | Audio track | `null` (default: no audio) or `AudioOptions(systemAudio:, microphone:, separateAudioPath:)` |

At **1080p / 30 FPS**, the current quality presets target approximately **5 / 9 / 16 Mbit/s** (low / medium / high). Actual file sizes depend on content and recording duration.

### Monitor discovery

```dart
final monitors = await recorder.getMonitors();

for (final monitor in monitors) {
  print('${monitor.name}: ${monitor.id}');
}
```

The monitor list includes display names, positions, and dimensions. The primary monitor is listed first.

### Window and region capture

```dart
final windows = await recorder.getWindows();
final notepad = windows.firstWhere((w) => w.processName == 'notepad.exe'); // Linux: no '.exe'.
await recorder.startRecording(
  RecordingOptions(outputPath: path, source: WindowSource(notepad.id)),
);

// Or a 1280x720 rectangle of the primary monitor:
await recorder.startRecording(
  RecordingOptions(
    outputPath: path,
    source: const RegionSource(x: 0, y: 0, width: 1280, height: 720),
  ),
);
```

A window keeps the video size it had at the start; when it is resized, its content is scaled to fit with black bars. If the window is closed (or a recorded monitor is disconnected), the recording finishes on its own: the file is saved and `finishedRecordings` emits a result with `endReason: RecordingEndReason.sourceClosed`.

### System dialog (Linux, Wayland)

In a Wayland session an app cannot list monitors and windows. The user chooses what to record in a dialog of the system:

```dart
final capabilities = await recorder.getCapabilities();

try {
  await recorder.startRecording(
    RecordingOptions(
      outputPath: path,
      source: capabilities.systemPicker
          ? const SystemPickerSource(reuseSelection: true)
          : const MonitorSource(),
    ),
  );
} on RecorderException catch (error) {
  if (error.code == RecorderErrorCode.selectionCancelled) {
    // The user closed the dialog. The state is idle again.
  }
}
```

`startRecording()` completes after the user has chosen. With `reuseSelection: true` the last choice is recorded again without asking, as long as it is available. `MonitorSource()` and `RegionSource` without a monitor id open the dialog too, for monitors only; sources with an id fail with `unsupportedPlatform`.

### Audio

```dart
final microphones = await recorder.getAudioDevices(); // The default one first.

await recorder.startRecording(
  RecordingOptions(
    outputPath: r'C:\Videos\talk.mp4',
    audio: AudioOptions(
      systemAudio: true, // What the speakers play.
      microphone: MicrophoneSource.device(microphones.first.id), // Or MicrophoneSource.defaultDevice().
      separateAudioPath: r'C:\Videos\talk.m4a', // Optional: .m4a (AAC) or .wav.
    ),
  ),
);
final result = await recorder.stopRecording();
print(result.audioPath); // C:\Videos\talk.m4a
```

System audio and the microphone are mixed into one AAC track (48 kHz stereo; 96, 128 or 192 kbit/s by `quality`), aligned with the video. Silence is recorded while nothing plays.

A microphone chosen with `MicrophoneSource.device` is never replaced by another one: while it is unplugged, silence is recorded.

### Pause and resume

```dart
await recorder.pauseRecording();  // State: paused.
await recorder.resumeRecording(); // State: recording.
```

The paused time is left out of the video and the audio. A paused recording can be stopped directly.

### Screenshots

```dart
// To a file; the extension must match the format.
final shot = await recorder.takeScreenshot(
  ScreenshotOptions(
    destination: ScreenshotDestination.file(r'C:\Pictures\screen.webp'),
    source: WindowSource(notepad.id),
    format: ImageFormat.webp,
    quality: 85,
  ),
);
print('${shot.path}: ${shot.width}x${shot.height}');

// Or to the clipboard (pasted as PNG or, on Windows, as a bitmap).
await recorder.takeScreenshot(
  const ScreenshotOptions(destination: ScreenshotDestination.clipboard()),
);
```

Screenshots take the same sources as recordings, plus `showCursor` and `resolution`. They are not available while a recording is running or paused.

### Recording states & errors

The `states` stream reports `idle`, `starting`, `recording`, `paused`, `stopping`, and `error`. Failures are surfaced as `RecorderException` with a `RecorderErrorCode`, including cases such as `alreadyRecording`, `invalidOutputPath`, `monitorNotFound`, `windowNotFound`, `invalidRegion`, `captureUnavailable`, `audioDeviceNotFound`, `audioUnavailable`, `notPaused`, `invalidImageFormat`, `selectionCancelled`, and `unsupportedPlatform`.

---

## Platform Support

| Platform | Status | Notes |
|---|---|---|
| **Windows** | ✅ Available | Windows 10 version 1903+; feature availability varies by Windows version |
| **Linux** | ✅ Available | X11 and Wayland; Ubuntu 24.04+, or another distribution with GStreamer 1.24 and PipeWire 1.0 |
| **macOS** | 🗓️ Planned | Native implementation not yet available |

### Features by platform

| Feature | Windows | Linux (X11) | Linux (Wayland) | macOS |
| :--- | :---: | :---: | :---: | :---: |
| Record a monitor | ✔️ | ✔️ | ✔️ ¹ | ❌ |
| Record a window | ✔️ | ✔️ | ✔️ ¹ | ❌ |
| Record a region of a monitor | ✔️ | ✔️ | ✔️ ¹ | ❌ |
| List monitors and windows | ✔️ | ✔️ | ❌ | ❌ |
| Choose the source in a system dialog | ❌ | ❌ | ✔️ | ❌ |
| Frame rate, quality and resolution | ✔️ | ✔️ | ✔️ | ❌ |
| Show or hide the cursor | ✔️ | ✔️ | ✔️ | ❌ |
| Hide the capture border | ✔️ ² | — | — | ❌ |
| Pause and resume | ✔️ | ✔️ | ✔️ | ❌ |
| System audio and microphone | ✔️ | ✔️ | ✔️ | ❌ |
| Separate audio file | ✔️ | ✔️ | ✔️ | ❌ |
| Screenshots | ✔️ | ✔️ | ✔️ ¹ | ❌ |
| Hardware H.264 encoder | ✔️ | ❌ | ❌ | ❌ |

¹ The user chooses the monitor or window in the system dialog; an app cannot choose one itself.<br>
² Windows 11. "—" means that the plugin draws no border there.

Call `getCapabilities()` to get this information at run time. What a platform does not support fails with `RecorderErrorCode.unsupportedPlatform`; only `hardwareEncoder` is ignored on Linux.

---

## How It Works

### Windows

```mermaid
flowchart LR
    A[Flutter / Dart API] --> B[Windows native plugin]
    B --> C[Windows Graphics Capture]
    C --> D[Direct3D 11]
    D --> E[Media Foundation]
    B --> G[WASAPI audio]
    G --> E
    E --> F[MP4 file: H.264 + AAC]
```

The Windows backend captures a monitor or a window, crops and scales frames on the GPU with the Direct3D 11 video processor when needed, and writes H.264 video using Media Foundation. Audio is captured with WASAPI (loopback for system audio), aligned to the video timeline, mixed and encoded to AAC. Screenshots are encoded with WIC (PNG, JPEG) and libwebp (WebP).

Frames are converted to NV12 on the GPU. The software encoder reads them back to system memory; with `hardwareEncoder: true` they stay on the GPU all the way to the hardware H.264 encoder (zero copy).

CPU use at 1080p, 60 FPS (15 s recordings on an RTX 3050 laptop, % of one core):

| Encoder | 15 FPS | 30 FPS | 60 FPS | 60 FPS scaled to 720p |
|---|---|---|---|---|
| Software (default) | ~32% | ~52% | ~91% | ~53% |
| Hardware (`hardwareEncoder: true`) | ~4% | ~6% | ~7% | — |

### Linux

The plugin takes the picture from the X server (X11) or, in a Wayland session, from PipeWire through the screen cast portal of the desktop. GStreamer crops, scales and converts the frames on the CPU, encodes them with OpenH264 and writes the MP4 file. Audio is captured from PipeWire or PulseAudio, aligned to the video timeline, mixed and encoded to AAC. Screenshots are encoded with GStreamer (PNG, JPEG) and libwebp (WebP).

---

## Known Limitations

This is an early-stage native recording library. Please review these constraints before using it in production:

- **On Linux,** there is no hardware encoder yet, and videos are limited to about 4K (3840x2160). `getWindows()` lists windows only with a window manager running, which every desktop has.
- **In a Wayland session,** the user chooses what to record or capture, also for every screenshot, unless `SystemPickerSource(reuseSelection: true)` can repeat the last choice.
- **System audio comes from the default output device** as a whole: one app's audio cannot be recorded alone. If the default device changes during a recording, the old device may still be recorded until it is unplugged.
- **One audio track:** system audio and the microphone are mixed, with no volume controls.
- **While paused,** the screen is still captured (nothing is written), so CPU use stays as it was.
- **Screenshots** cannot be taken during a recording. WebP images are limited to 16383 px per side. The clipboard always gets a lossless image.
- **First build needs network access:** libwebp is downloaded by CMake.
- **One active recording per process.** A region must lie inside a single monitor.
- **Output resolution:** the source size, or smaller with `resolution` (odd dimensions are rounded down to even). A window's video size is fixed when recording starts.
- **Windows feature differences:** cursor control requires Windows 10 version 2004+; hiding the capture border requires Windows 11. Older systems ignore unsupported options.
- **Software encoding is the default.** CPU consumption increases with frame rate, resolution, and screen activity.
- **Hardware encoding is tested on NVIDIA only.** AMD and Intel encoders are used through the same Media Foundation interface and should work; if one cannot be used, the recording falls back to the software encoder (check `RecordingResult.encoder`).
- **Bitrate is an average**, not a strict per-second limit; very short clips may be larger than expected.
- **On Windows, each new window costs about one OS handle** for the life of the process (a Windows Graphics Capture limitation). Recording the same window again costs nothing.
- **A minimized window** produces no new frames; the video repeats its last frame until it is restored.

The recorder maintains a constant output frame rate by repeating the last frame when the display is static and skipping frames if the encoder falls behind.

---

## Migration

Upgrading over several versions? Follow every step from your version up to the new one. All changes are listed in the [changelog](CHANGELOG.md).

### From 0.5.0 to 0.6.0

Only an exhaustive `switch` needs new cases:

- `CaptureSource` has a new subclass, `SystemPickerSource`.
- `RecorderErrorCode` has a new value, `selectionCancelled`.

Custom `DesktopScreenRecorderPlatform` implementations must also implement `getCapabilities()`.

### From 0.4.0 to 0.5.0

No changes are required. `RecordingResult` has a new field, `encoder`.

### From 0.3.0 to 0.4.0

Only an exhaustive `switch` over `RecordingState` needs a new case: `paused`.

### From 0.2.0 to 0.3.0

`monitorId` still works but is deprecated. Use `source` instead:

```dart
// Before
RecordingOptions(outputPath: path, monitorId: id);

// After
RecordingOptions(outputPath: path, source: MonitorSource(monitorId: id));
```

### From 0.1.0 to 0.2.0

`startRecording` takes a `RecordingOptions` object:

```dart
// Before
await recorder.startRecording(outputPath: path, fps: 30);

// After
await recorder.startRecording(
  RecordingOptions(outputPath: path, fps: 30),
);
```

---

## Roadmap

| Milestone | Status |
|---|---|
| Windows MP4 / H.264 screen recording | ✅ |
| FPS and quality controls | ✅ |
| Multi-monitor selection | ✅ |
| Cursor and capture-border options | ✅ |
| Optional hardware H.264 encoding | ✅ |
| Window and region capture | ✅ |
| Microphone and system audio | ✅ |
| Pause and resume | ✅ |
| Screenshots (PNG, JPEG, WebP, clipboard) | ✅ |
| Output resolution controls | ✅ |
| Zero-copy GPU encoding | ✅ |
| Linux backend (X11 and Wayland) | ✅ |
| Hardware H.264 encoding on Linux | Planned |
| macOS backend | Planned |

The roadmap is directional and may change as the project evolves.

---

## Development & Testing

### Requirements

**Windows:** Windows 10 version 1903 or later, Flutter, Visual Studio with **Desktop development with C++**, and a Windows 10/11 SDK. Enable Windows Developer Mode if Flutter requires symlink support.

**Linux:** Ubuntu 24.04 or later, Flutter with its Linux desktop requirements, and the packages from [Install](#1-install).

### Run the example

```bash
git clone https://github.com/Roman-Dzerkal/desktop_screen_recorder.git
cd desktop_screen_recorder/example
flutter pub get
flutter run -d windows   # or: -d linux
```

### Run tests

```bash
# Dart unit tests (from the repository root)
flutter test

# Real-screen integration tests (from example/)
cd example
flutter test integration_test -d windows

# On Linux, on a virtual screen (needs Xvfb, openbox and pulseaudio)
DSR_TEST_WM=openbox ../linux/test/run_tests.sh flutter test integration_test -d linux
```

Native Google Test coverage and repeated-recording stress tests are also part of the development workflow. Tests that capture the screen require an interactive desktop session; the audio sync tests play a short beep on the default output device.

---

## Contributing

**I'm open to collaboration!** 🤝

If you work with Flutter, Dart, C++, Windows or Linux APIs, graphics capture, video encoding, or desktop tooling, I'd love to hear your ideas.

Contributions are welcome in native backends, performance, API design, testing, documentation, and platform support.

[Open an issue](https://github.com/Roman-Dzerkal/desktop_screen_recorder/issues) to discuss a feature, report a bug, or propose a collaboration.

---

## License

Licensed under the [MIT License](LICENSE).

<div align="center">

**Built for the Flutter desktop community.**

[pub.dev](https://pub.dev/packages/desktop_screen_recorder) · [Issues](https://github.com/Roman-Dzerkal/desktop_screen_recorder/issues) · [GitHub](https://github.com/Roman-Dzerkal/desktop_screen_recorder)

⭐ If this project is useful to you, consider starring the repository.

</div>
