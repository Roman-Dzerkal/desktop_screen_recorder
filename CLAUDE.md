# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project status (read first)

This is a Flutter desktop plugin (`desktop_screen_recorder`, Windows/Linux/macOS) reconstructed from the pub.dev v0.0.1 archive (git tag `v0.0.1`). See [RECOVERY.md](RECOVERY.md):

- The Dart API for recording exists (see "Channel contract" below), but native code on all platforms is still the stock `flutter create --template=plugin` scaffold that only implements `getPlatformVersion`. **No screen recording exists yet.**
- README feature claims (MP4/H.264 capture, low CPU, etc.) are aspirational, not implemented.
- Planned next milestone: Windows MVP v0.1.0 (MP4/H.264 capture + encoding).
- Do not publish the development branch to pub.dev as a working recorder until the implementation and tests are complete.

## Design rules

All code — Dart and native (C++, Swift) — **must follow SOLID**:

- **S:** one responsibility per class. For example, capture, frame conversion, encoding, session lifecycle and channel handling are separate classes. Don't grow `desktop_screen_recorder_plugin.cpp` into a god object.
- **O:** add features through new implementations, such as a new capture source or encoder, not by adding branches to working classes.
- **L:** every implementation of an abstraction must honor its contract: states, error codes, and `stopRecording` completing only after finalization.
- **I:** keep interfaces small and focused. Don't force a capture source to know about encoding.
- **D:** high-level components (`RecordingSession`, `RecorderController`) depend on interfaces (capture source, video encoder), not on WGC or Media Foundation directly, so they can be swapped and tested with fakes.

## Commands

Run from the repo root unless noted.

```sh
flutter pub get
flutter analyze
flutter test                                              # Dart unit tests (test/)
flutter test test/desktop_screen_recorder_test.dart       # single file
flutter test --plain-name "getPlatformVersion"            # single test by name

# Example app (exercises the plugin on a real platform)
cd example && flutter run -d windows        # or linux / macos
cd example && flutter test integration_test -d windows
```

Native unit tests (Google Test, Windows and Linux only) are compiled only when the **example** app is built — the plugin CMake files gate them on `include_desktop_screen_recorder_tests`, which the example sets. Build the example first (`cd example && flutter build windows --debug`), then run `example/build/windows/x64/plugins/desktop_screen_recorder/Debug/desktop_screen_recorder_test.exe` (add `--gtest_filter=WgcCaptureTest.*` to run a single suite or test). The `WgcCapture` tests capture the real primary monitor, so they need an interactive desktop session.

## Architecture

Standard federated-style plugin layering, all in one package:

- `lib/desktop_screen_recorder.dart` — public API class `DesktopScreenRecorder`; thin wrapper that delegates to `DesktopScreenRecorderPlatform.instance`.
- `lib/desktop_screen_recorder_platform_interface.dart` — abstract `DesktopScreenRecorderPlatform` (`plugin_platform_interface` token-verified). New API methods must be added here first (default body throws `UnimplementedError`).
- `lib/desktop_screen_recorder_method_channel.dart` — default implementation over `MethodChannel('desktop_screen_recorder')`.
- Native handlers, each dispatching on the method name and returning NotImplemented otherwise:
  - Windows: `windows/desktop_screen_recorder_plugin.cpp` (C++ class `DesktopScreenRecorderPlugin`, registered via the C API shim `DesktopScreenRecorderPluginCApi` in `*_c_api.cpp` — that is the `pluginClass` in `pubspec.yaml`).
  - Linux: `linux/desktop_screen_recorder_plugin.cc` (GObject/FlMethodChannel).
  - macOS: `macos/Classes/DesktopScreenRecorderPlugin.swift` (podspec in `macos/`).

Adding a method means touching all layers: platform interface → method channel impl → public API → each native handler (same channel name and method string), plus the mock in `test/desktop_screen_recorder_test.dart` (it `implements` the platform interface, so it breaks when methods are added).

Public types (`RecordingState`, `RecordingResult`, `RecorderException`/`RecorderErrorCode`) live in `lib/src/` and are re-exported from `lib/desktop_screen_recorder.dart`. Output path (`.mp4`) and FPS (`DesktopScreenRecorder.supportedFps`) are validated in Dart before reaching the platform.

### Channel contract (native side must implement)

- MethodChannel `desktop_screen_recorder`:
  - `startRecording` — args `{outputPath: String, fps: int}`; complete once the state is `recording`.
  - `stopRecording` — return `{path: String, durationMicros: int, width: int, height: int}`; complete only after the MP4 is finalized. `durationMicros` is the video timeline length, not wall-clock time.
  - `getState` — return a state name: `idle | starting | recording | stopping | error`.
- EventChannel `desktop_screen_recorder/states` — emits state names; failures are sent as stream errors.
- Errors: `PlatformException` whose `code` is a `RecorderErrorCode` name (`alreadyRecording`, `notRecording`, `captureUnavailable`, `encoderUnavailable`, `fileAccessDenied`, `recordingFailed`, `finalizationFailed`, ...); put diagnostics such as the HRESULT in `details`. Unknown codes map to `unknown`; a missing native method maps to `unsupportedPlatform`.

## Windows MVP v0.1.0 design (agreed, not yet implemented)

Primary monitor only, MP4/H.264, no audio, one session per process, no FFmpeg. C++/WinRT: Windows Graphics Capture (D3D11, free-threaded frame pool) → bounded frame queue (drop frames on overload, keep correct timestamps) → BGRA→NV12 conversion → Media Foundation Sink Writer. Code lives in `windows/src/`. Done:
- `recorder_error.h`: error codes must match the Dart enum.
- `capture_source.h`: `ICaptureSource`. A frame's texture is valid only inside the callback, so copy it.
- `d3d11_device`: one device shared by capture and encoder, multithread-protected.
- `wgc_capture`: primary monitor.
- `video_encoder.h` + `mf_video_encoder`: `IVideoEncoder`; the Sink Writer gets RGB32 read back from the GPU and does BGRA→NV12 itself. It tries the hardware encoder first, then software. Sizes are rounded down to even. A separate `frame_converter` and a zero-copy GPU path are possible later optimizations behind the same interface.
- `latest_frame_slot`: size-1 queue that keeps the newest frame.
- `recording_session`: writes at a constant `fps` from a worker thread. It repeats the last frame on a static screen and skips frames when the encoder lags, so the video timeline matches wall-clock time. Frame 0 is always written.

Still to do: `recorder_controller` (state machine and single-session rule) and the MethodChannel/EventChannel wiring in the plugin. Every new `.cpp`/`.h` must be added to `PLUGIN_SOURCES` in `windows/CMakeLists.txt`, and new tests to the test executable there. Hardware H.264 is not guaranteed, so fall back to the software encoder. Work happens on the `feature/windows-screen-recording` branch.

## Notes

- The plugin and its tests compile as **C++20** (`apply_plugin_settings` in `windows/CMakeLists.txt`). In C++17 mode C++/WinRT includes `<experimental/coroutine>`, which MSVC 14.5x rejects. The same function defines `NOMINMAX` and links the system libraries (D3D11, DXGI, WinRT, Media Foundation). Include `<mfidl.h>` before `<mfreadwrite.h>`. The example's `apply_standard_settings` adds `/W4 /WX`, so warnings fail the build.
- `windows/CMakeLists.txt` sets `CMAKE_POLICY_VERSION_MINIMUM 3.5` before fetching googletest 1.11.0; this is needed for newer CMake versions — keep it.
- `example/analysis_options.yaml` excludes `build/` and the platform directories from analysis.
