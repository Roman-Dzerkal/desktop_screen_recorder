# 🎥 Desktop Screen Recorder

![Desktop Screen Recorder — native screen recording for Flutter desktop apps](https://raw.githubusercontent.com/Roman-Dzerkal/desktop_screen_recorder/main/doc/banner.png)

**Native desktop screen recording for Flutter.**

An open-source Flutter plugin focused on bringing reliable, high-performance screen recording to desktop applications.

Built with a **Windows-first approach**, with the long-term goal of supporting Windows, macOS, and Linux through native platform implementations.

![Flutter](https://img.shields.io/badge/Flutter-Desktop-02569B?logo=flutter&logoColor=white)
![Dart](https://img.shields.io/badge/Dart-Plugin-0175C2?logo=dart&logoColor=white)
![Platform](https://img.shields.io/badge/Platform-Windows-blue)
![Status](https://img.shields.io/badge/Status-Early_Release-yellow)
![Contributions](https://img.shields.io/badge/Contributions-Welcome-brightgreen)

> 🚀 **v0.2.0 — monitor selection and recording options (Windows)**
>
> Records any monitor to MP4 (H.264) on Windows, with quality presets, cursor and border control and an opt-in hardware encoder. macOS and Linux are planned. See **Known limitations** below before using it in production.

## ✨ Vision

Screen recording should feel like a natural part of a Flutter desktop application — without requiring developers to build and maintain complex native recording pipelines themselves.

Desktop Screen Recorder aims to provide:

- 🎬 **Native screen capture** — powered by platform-specific APIs.
- ⚡ **Performance-focused recording** — designed to minimize unnecessary overhead.
- 📦 **MP4 output** — with H.264 video encoding.
- 🎛️ **Simple Flutter API** — start, stop, and configure recordings from Dart.
- 🖥️ **Cross-platform architecture** — Windows first, macOS and Linux planned.
- 🔓 **Open-source development** — transparent progress and community contributions.

## 🖥️ Platform Support

| Platform | Status |
|---|---|
| 🪟 Windows | ✅ Available (v0.2.0) |
| 🍎 macOS | 📋 Planned |
| 🐧 Linux | 📋 Planned |

The initial implementation targets Windows using native technologies such as **Windows Graphics Capture**, **Direct3D 11**, and **Media Foundation**.

## ✅ Features (v0.2.0, Windows)

- 🖥️ Records **any connected monitor** at its native resolution (odd sizes are rounded down to even). `getMonitors()` lists monitors with their name, position and size; the primary monitor is the default.
- 🎬 **MP4 / H.264** output through Media Foundation — no FFmpeg or other bundled binaries.
- ⏱️ **Constant frame rate**: 15, 24, 30 or 60 fps. The last frame is repeated on a static screen and frames are skipped when the encoder lags, so the video length matches the real recording time.
- 🎚️ **Quality presets** `low`, `medium`, `high` (about 5, 9 and 16 Mbit/s at 1080p30).
- 🖱️ **Mouse cursor** on or off (Windows 10 2004+).
- 🟨 **Hide the yellow capture border** (Windows 11).
- ⚡ **Opt-in hardware H.264 encoder** with automatic fallback to software — about 2.5× less CPU.
- 🔁 **Recording states** (`idle`, `starting`, `recording`, `stopping`, `error`) as a `Stream`.
- 🧯 **Typed errors** — `RecorderException` with a `RecorderErrorCode`; a failure during recording is reported on the state stream and the session is released automatically.
- ✅ `stopRecording()` completes only after the MP4 is finalized and returns its path, duration and size.
- 🧪 Covered by Dart unit tests, native Google Test tests and an end-to-end integration test; checked with 200 sequential recordings for handle and memory leaks.

## ⚠️ Known limitations

- **Windows only** (Windows 10 version 1903 or later). On macOS and Linux every call fails with `RecorderErrorCode.unsupportedPlatform`.
- **One monitor per recording** — no window or region capture yet, and the output always has the monitor's resolution.
- **No audio** — video only.
- **Software H.264 encoder by default.** At 1080p it uses roughly half a CPU core at 15–30 fps and about one core at 60 fps, more when the screen changes a lot. The hardware encoder (`hardwareEncoder: true`) uses about 2.5× less CPU, but the NVIDIA driver leaks about 5 OS handles per recording — fine for a few recordings per session, not for an app that records around the clock.
- The bitrate is an average over a few seconds: very short recordings (1–2 s) can be up to twice as large as the preset suggests.
- Frames are copied through system memory before encoding (no zero-copy GPU path yet).
- The yellow capture border can only be hidden on Windows 11; the cursor setting needs Windows 10 version 2004 or later. On older versions these options are ignored.
- One recording at a time per process.
- Unplugging a monitor during a recording has not been tested manually yet.

## 🗺️ Roadmap

### Phase 1 — Windows MVP

- [x] Capture the primary display
- [x] Encode video using H.264
- [x] Save recordings as MP4
- [x] Start and stop recording from Flutter
- [x] Configurable frame rate
- [x] Recording states and error handling
- [x] Functional Flutter example application

### Phase 2 — Extended Recording Features

- [x] Select a specific monitor
- [ ] Capture individual application windows
- [ ] Capture a screen region
- [ ] System audio and microphone recording
- [ ] Pause and resume
- [x] Show or hide the mouse cursor
- [x] Capture without the Windows 11 yellow border
- [x] Configure recording quality
- [ ] Limit the output resolution
- [x] Opt-in hardware H.264 encoder
- [ ] Zero-copy GPU encoding to reduce CPU usage
- [ ] Expand automated testing

### Phase 3 — Cross-Platform Support

- [ ] macOS implementation
- [ ] Linux implementation
- [ ] Unified cross-platform API

### Later

- [ ] Webcam overlay
- [ ] HEVC (H.265) output

*The roadmap represents current development goals and may evolve.*

## 🚀 Usage

```dart
final recorder = DesktopScreenRecorder();

recorder.states.listen((state) => print('State: $state'));

final monitors = await recorder.getMonitors(); // primary first

await recorder.startRecording(
  RecordingOptions(
    outputPath: r'C:\Videos\recording.mp4',
    fps: 30,                          // 15, 24, 30 or 60
    monitorId: monitors.first.id,     // null = primary monitor
    quality: VideoQuality.high,       // low, medium (default), high
    showCursor: true,
    showBorder: false,                // Windows 11 only
    hardwareEncoder: false,           // opt-in, see Known limitations
  ),
);

final result = await recorder.stopRecording();
print('${result.path}: ${result.duration}, ${result.width}x${result.height}');
```

Errors are thrown as `RecorderException` with a typed `code` (for example `alreadyRecording`, `invalidOutputPath`, `monitorNotFound`, `captureUnavailable`).

**Upgrading from 0.1.0:** `startRecording(outputPath: path, fps: 30)` became `startRecording(RecordingOptions(outputPath: path, fps: 30))`.

## 📦 Installation

The package is available on [pub.dev](https://pub.dev/packages/desktop_screen_recorder).

```bash
flutter pub add desktop_screen_recorder
```

**Note:** Version 0.2.0 supports Windows only. Earlier versions (0.0.1) were an empty plugin skeleton without a recording API.

## 🛠️ Development

Clone the repository:

```bash
git clone https://github.com/Roman-Dzerkal/desktop_screen_recorder.git
cd desktop_screen_recorder
```

Install dependencies:

```bash
flutter pub get
```

Run the example application on Windows:

```bash
cd example
flutter run -d windows
```

### Requirements (Windows)

- Windows 10 version 1903 or later (required by Windows Graphics Capture).
- Visual Studio with the **Desktop development with C++** workload and a Windows 10/11 SDK (developed with Visual Studio 2026).
- **Developer Mode** enabled — Flutter needs symlink support to build plugins:
  `start ms-settings:developers`

### Running tests

Dart unit tests:

```bash
flutter test
```

End-to-end test that records the real screen through the plugin:

```bash
cd example
flutter test integration_test -d windows
```

Native Windows tests (Google Test) are built together with the example app:

```bash
cd example
flutter build windows --debug
build\windows\x64\plugins\desktop_screen_recorder\Debug\desktop_screen_recorder_test.exe
```

Some native tests record the real primary monitor, so run them in an interactive desktop session.

## 🤝 Collaboration & Contributions

**I'm actively looking for developers who would like to collaborate on this project!**

Whether you're experienced with Flutter, Dart, C++, Windows APIs, video encoding, or desktop development, your ideas and contributions are welcome.

There are several ways to get involved:

- Contribute native platform implementations.
- Help design and improve the public Flutter API.
- Review code and suggest architectural improvements.
- Improve performance, stability, and testing.
- Report bugs, propose features, or improve documentation.

If you're interested in building this project together, feel free to [open an issue](https://github.com/Roman-Dzerkal/desktop_screen_recorder/issues) or start a discussion through the repository.

**Let's make desktop screen recording easier for Flutter developers. 🚀**

## ⭐ Support the Project

If you find this project interesting or useful, consider giving it a ⭐ on GitHub.

It helps other Flutter developers discover the project and supports its growth.

## 📄 License

See the repository's LICENSE file for licensing details.

---

**Built for the Flutter desktop community.**