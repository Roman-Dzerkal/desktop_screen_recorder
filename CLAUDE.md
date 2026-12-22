# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project status (read first)

This is a Flutter desktop plugin (`desktop_screen_recorder`, Windows/Linux/macOS) reconstructed from the pub.dev v0.0.1 archive (git tag `v0.0.1`). See [RECOVERY.md](RECOVERY.md):

- **Windows:** v0.1.0 (Windows MVP) is done: the primary monitor is recorded to an H.264/MP4 file end to end from Flutter. README "Features" and "Known limitations" describe exactly what 0.1.0 does; keep them in sync with the code.
- **macOS and Linux:** native code is still the stock `flutter create --template=plugin` scaffold, which answers only the removed `getPlatformVersion`. `pubspec.yaml` registers only the `windows` platform, so recording calls fail there with `unsupportedPlatform`. Register a platform again only once it has a real implementation.
- Next milestone: Phase 2 of the README roadmap (monitor/window/region selection, audio, pause/resume, hardware encoder opt-in, zero-copy GPU path).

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
flutter test --plain-name "states maps events and errors"  # single test by name

# Example app (exercises the plugin on a real platform)
cd example && flutter run -d windows        # or linux / macos
cd example && flutter test integration_test -d windows   # records the real screen (~3 s)
cd example && flutter test                               # widget test with a fake platform
```

Native unit tests (Google Test, Windows and Linux only) are compiled only when the **example** app is built — the plugin CMake files gate them on `include_desktop_screen_recorder_tests`, which the example sets. Build the example first (`cd example && flutter build windows --debug`), then run `example/build/windows/x64/plugins/desktop_screen_recorder/Debug/desktop_screen_recorder_test.exe` (add `--gtest_filter=WgcCaptureTest.*` to run a single suite or test). The `WgcCapture` tests capture the real primary monitor, so they need an interactive desktop session.

Release acceptance (`windows/test/acceptance_test.cpp`): `Fps/AcceptanceTest.*` records 3 s at each supported fps, with the software encoder and with the hardware encoder allowed, through the real controller and factory and prints frames and CPU %. `ScaledAcceptanceTest.RecordsScaledDownAt60Fps` records 60 fps scaled to 720p and prints CPU %. The stress tests (200 sequential recordings each, under a minute, print handles and memory per block) are disabled by default: `DISABLED_TwoHundredSequentialRecordingsDoNotLeak` (software, asserts no leak), `DISABLED_ScaledRecordingsDoNotLeak` (software scaled to 720p through the GPU scaler, asserts no leak) `DISABLED_HardwareEncoderLeakReport` (hardware, report only) and `DISABLED_WindowRecordingsLeakReport` (60 new windows, then one window 60 times; report only, measured ~1 handle per new window). Run them with `--gtest_also_run_disabled_tests --gtest_filter=AcceptanceStress*`. Run both before a release and after touching capture, encoder or session-factory code.

## Architecture

Standard federated-style plugin layering, all in one package:

- `lib/desktop_screen_recorder.dart` — public API class `DesktopScreenRecorder`; thin wrapper that delegates to `DesktopScreenRecorderPlatform.instance`.
- `lib/desktop_screen_recorder_platform_interface.dart` — abstract `DesktopScreenRecorderPlatform` (`plugin_platform_interface` token-verified). New API methods must be added here first (default body throws `UnimplementedError`).
- `lib/desktop_screen_recorder_method_channel.dart` — default implementation over `MethodChannel('desktop_screen_recorder')`.
- Native handlers, each dispatching on the method name and returning NotImplemented otherwise:
  - Windows: `windows/desktop_screen_recorder_plugin.cpp` (C++ class `DesktopScreenRecorderPlugin`, registered via the C API shim `DesktopScreenRecorderPluginCApi` in `*_c_api.cpp` — that is the `pluginClass` in `pubspec.yaml`). It is only the channel layer: argument decoding, UTF-8↔UTF-16 paths, replies and events. Everything else lives in `windows/src/` (see below).
  - Linux: `linux/desktop_screen_recorder_plugin.cc` (GObject/FlMethodChannel).
  - macOS: `macos/Classes/DesktopScreenRecorderPlugin.swift` (podspec in `macos/`).

Adding a method means touching all layers: platform interface → method channel impl → public API → each native handler (same channel name and method string), plus the mock in `test/desktop_screen_recorder_test.dart` (it `implements` the platform interface, so it breaks when methods are added).

Public types (`RecordingOptions`, `CaptureSource` (sealed: `MonitorSource`, `WindowSource`, `RegionSource`), `Monitor`, `DesktopWindow`, `VideoQuality`, `VideoResolution`, `RecordingEndReason`, `RecordingState`, `RecordingResult`, `RecorderException`/`RecorderErrorCode`, `AudioOptions`, `MicrophoneSource`, `AudioDevice`, `ScreenshotOptions`, `ScreenshotDestination` (sealed: file or clipboard), `ImageFormat`, `Screenshot`) live in `lib/src/` and are re-exported from `lib/desktop_screen_recorder.dart`. `startRecording` takes one `RecordingOptions`; `lib/src/validation/recording_options_validator.dart` checks the output path (`.mp4`), FPS (`RecordingOptions.supportedFps`) and the source (non-empty monitor id, non-zero window id, region with x, y >= 0 and at least 2x2; shared with screenshots in `capture_source_validator.dart`) and the audio options (at least one audio source, non-blank microphone id, separate audio path `.m4a`/`.wav` and different from the video path) in Dart before they reach the platform. `screenshot_options_validator.dart` checks quality 1..100 and that a file extension matches the format (`invalidImageFormat`).

### Channel contract (native side must implement)

- MethodChannel `desktop_screen_recorder`:
  - `getMonitors` — return a list of `{id: String, name: String, x: int, y: int, width: int, height: int, isPrimary: bool}` in physical pixels. `id` is the GDI device name (`\\.\DISPLAY1`).
  - `getWindows` — return a list of `{id: int (HWND), title: String, processName: String, x: int, y: int, width: int, height: int, isMinimized: bool}` in physical pixels.
  - `startRecording` — args `{outputPath: String, fps: int, source: Map?, showCursor: bool, showBorder: bool, quality: low|medium|high, resolution: original|p720|p1080|p1440|p2160, hardwareEncoder: bool, audio: Map?}`; complete once the state is `recording`. `source` is `{type: monitor, monitorId: String?}` (null id or absent source = primary monitor), `{type: window, windowId: int}` or `{type: region, monitorId: String?, x, y, width, height: int}` (relative to the monitor, physical pixels). `resolution` limits the long and the short side (p1080 = 1920 and 1080), never upscales. An unknown monitor fails with `monitorNotFound`, an unknown window with `windowNotFound`, a region outside its monitor with `invalidRegion`. `audio` is null (no audio) or `{systemAudio: bool, microphone: {deviceId: String?}?, separateAudioPath: String?}` (null `deviceId` = default microphone); until audio is implemented the Windows plugin answers a non-null `audio` with `audioUnavailable`.
  - `stopRecording` — return `{path: String, durationMicros: int, width: int, height: int, endReason: stopRequested|sourceClosed, audioPath: String?}`; complete only after the MP4 is finalized. `durationMicros` is the video timeline length, not wall-clock time.
  - `getState` — return a state name: `idle | starting | recording | paused | stopping | error`.
  - `pauseRecording` / `resumeRecording` — no args; fail with `notRecording` / `notPaused` in the wrong state. (0.4.0, not implemented on Windows yet.)
  - `getAudioDevices` — return a list of `{id: String, name: String, isDefault: bool}` (capture devices). (0.4.0, not implemented yet.)
  - `takeScreenshot` — args `{source: Map, destination: {type: file, path: String} | {type: clipboard}, format: png|jpeg|webp, quality: int 1..100, showCursor: bool, resolution: ...}`; return `{path: String?, width: int, height: int}` (`path` null for the clipboard). Fails with `alreadyRecording` while a recording is active. (0.4.0, not implemented yet.)
- EventChannel `desktop_screen_recorder/states` — emits state names (`String`) and, for every finalized recording, a result map like `stopRecording` returns (Dart exposes them as `finishedRecordings`); failures are sent as stream errors. When the source is closed (window closed, monitor disconnected) the recording finishes normally: the file is finalized, the state goes to `idle` and a result with `endReason: sourceClosed` is sent; a later `stopRecording` fails with `notRecording`.
- Errors: `PlatformException` whose `code` is a `RecorderErrorCode` name (`alreadyRecording`, `notRecording`, `captureUnavailable`, `encoderUnavailable`, `fileAccessDenied`, `recordingFailed`, `finalizationFailed`, `monitorNotFound`, `windowNotFound`, `invalidRegion`, `audioDeviceNotFound`, `audioUnavailable`, `notPaused`, `invalidImageFormat`, ...); put diagnostics such as the HRESULT in `details`. Unknown codes map to `unknown`; a missing native method maps to `unsupportedPlatform`.

## Windows design (v0.1.0 MVP, extended in 0.2.0 and 0.3.0)

A monitor, a window or a region of a monitor, MP4/H.264, no audio, one session per process, no FFmpeg. C++/WinRT: Windows Graphics Capture (D3D11, free-threaded frame pool) → bounded frame queue (drop frames on overload, keep correct timestamps) → BGRA→NV12 conversion → Media Foundation Sink Writer. Code lives in `windows/src/`. Done:
- `recorder_error.h`: error codes must match the Dart enum.
- `capture_source.h`: `ICaptureSource`. A frame's texture is valid only inside the callback, so copy it.
- `d3d11_device`: one device shared by capture and encoder, multithread-protected.
- `wgc_capture`: captures a monitor or a window given its `GraphicsCaptureItem` and `CaptureOptions` (`show_cursor`, `show_border`), applied to the session before `StartCapture`. `CreateItemForWindow` fails with `kWindowNotFound`. When the content size changes (a resized window) the frame callback recreates the frame pool at the new size. `ICaptureSource::Start` takes an `on_closed` handler, called once when the monitor or window goes away (no frames follow; without a handler it is reported as an error). WGC did not raise `GraphicsCaptureItem.Closed` for a destroyed window in tests, so for a window (`ForItem(..., window)`) a watcher thread also polls `IsWindow` every 100 ms; whichever comes first wins. Both are cosmetic and best effort: they are skipped when `ApiInformation` reports the property missing (cursor needs Windows 10 2004, border removal Windows 11) and failures never fail the recording.
- `capture_access`: `IsBorderlessCaptureAllowed()` asks `GraphicsCaptureAccess::RequestAccessAsync(Borderless)` once per process and caches the answer. It blocks on an async call, so it must not run on the STA UI thread; it runs on the controller's MTA executor thread.
- `monitor_provider.h` (`IMonitorProvider`, `MonitorInfo`, `ResolveMonitor`) + `win32_monitor_provider`: lists monitors with `EnumDisplayMonitors` (primary first) and friendly names from `QueryDisplayConfig`. The monitor id is the GDI device name (`\\.\DISPLAY1`). `List()` switches the thread to per-monitor-v2 DPI awareness so sizes are physical pixels even in a DPI-unaware host such as the test exe. An empty id resolves to the primary monitor; an unknown id throws `kMonitorNotFound`. Tests inject `test/fake_monitor_provider.h`.
- `bitrate_policy`: `VideoQuality` (mirrors the Dart enum) and `BitrateFor(quality, w, h, fps)`: 0.08/0.15/0.25 bits per pixel for low/medium/high, each clamped to its own range (low 1–20, medium 2–40, high 3–60 Mbit/s), so low < medium < high for every size. Medium equals the 0.1.0 bitrate. `RecordingSession` computes the bitrate and passes it in `VideoEncoderConfig::bitrate`; the encoder only applies it. The software encoder's rate control averages over a few seconds and the first key frame is expensive, so clips of 1–2 s overshoot low targets (~2x); over 8 s it stays within ~15%.
- `video_encoder.h` + `mf_video_encoder`: `IVideoEncoder`; the Sink Writer gets RGB32 read back from the GPU and does BGRA→NV12 itself. `allow_hardware = true` tries the hardware encoder first, then software; `is_hardware()` tells which one the Sink Writer picked (the encoder MFT carries `MFT_ENUM_HARDWARE_URL_Attribute`). Production passes `RecordingOptions::hardware_encoder`, which is **false** by default (Dart `hardwareEncoder` opt-in): the NVIDIA hardware H.264 MFT leaked ~7–14 handles per recording with no plateau (found by the stress test). Hardware cuts CPU about 2.5x (1080p60: ~100% → ~40% of one core). Media Foundation is started once per process (`EnsureMediaFoundationStarted`) and never shut down; `MFShutdown` per encoder leaked ~24 handles. Sizes are rounded down to even. A separate `frame_converter` and a zero-copy GPU path are possible later optimizations behind the same interface.
- `latest_frame_slot`: size-1 queue that keeps the newest frame. Its textures grow (never shrink) when a window grows; `Snapshot()` returns the texture and the content size, which the frame processor uses as the source area.
- `window_provider.h` (`IWindowProvider`, `WindowInfo`, `WindowId`/`WindowHandle`: the Dart id is the HWND as int64) + `win32_window_provider`: `EnumWindows` in z-order, filtered like Alt+Tab (visible, not cloaked, not tool windows, owned windows only with `WS_EX_APPWINDOW`, non-empty title, not `Progman`/`WorkerW`). Bounds from `DWMWA_EXTENDED_FRAME_BOUNDS` with per-monitor-v2 DPI awareness. Tests inject `test/fake_window_provider.h`; real-window tests use `test/test_window.h`.
- `frame_processor.h` (`IFrameProcessor`, `FrameRect`, `PassthroughProcessor`) + `video_processor_scaler`: the step between the slot and the encoder that turns a captured frame into a frame of the video size. `VideoProcessorScaler` uses the D3D11 video processor (fixed-function GPU hardware, BGRA in and out, full-range RGB, auto-processing off): source = optional crop clipped to the frame content, scaled to fit the output keeping the aspect ratio, centered, black bars. It recreates the processor when the input texture size changes and caches the input view per texture. An empty source area clears the output instead of calling `VideoProcessorBlt` (the driver crashed on empty rectangles). `PassthroughProcessor` returns the frame itself.
- `resolution_policy`: `VideoResolution` (mirrors the Dart enum), `FitResolution` (limits the long and the short side, never upscales, scaled sizes rounded down to even, at least 2x2) and `FitInside` (letterbox rectangle). The factory uses `PassthroughProcessor` when the size does not change, otherwise `VideoProcessorScaler`. Scaling 1080p60 to 720p cut software-encoder CPU from ~90% to ~53% of one core.
- `recording_session`: writes at a constant `fps` from a worker thread. It takes an optional `IFrameProcessor` (null = passthrough at the capture size), opens the encoder at the processor output size and computes the bitrate from it. It repeats the last frame on a static screen and skips frames when the encoder lags, so the video timeline matches wall-clock time. Frame 0 is always written.

- `capture_target.h`: `CaptureTarget = std::variant<MonitorTarget, WindowTarget, RegionTarget>` (mirrors the Dart `CaptureSource`); `RecordingOptions::source` holds it, the primary monitor by default.
- `recording_session_interface.h` (`IRecordingSession`, `RecordingOptions`) + `session_factory` (`WgcSessionFactory`, formerly `MonitorSessionFactory`): the controller depends only on the interface; its `SessionFactory` receives the `RecordingOptions`. The factory visits `options.source` with one `Plan` overload per target type, which returns the capture source and an optional crop; `CreateProcessor` then picks passthrough or the GPU scaler. A window always goes through the GPU scaler (`CapturePlan::resizable`), so a resized window is fitted into the video size fixed at start, with black bars. Window items are cached per HWND (dropped once the window is gone); each new window still costs ~1 OS handle for the life of the process. A region is the monitor capture cropped on the GPU; it is checked against the monitor size (`kInvalidRegion`, 64-bit sums so `x + width` cannot wrap). Tests inject `test/fake_recording_session.h`. The factory caches the D3D device (recreated when the device is removed) and one `GraphicsCaptureItem` per monitor id (recreated when that id gets a different `HMONITOR`): creating them per session leaked handles and memory.
- `recorder_controller`: state machine (idle/error → starting → recording → stopping → idle; failures → error) and the one-session rule. Session work runs on a `serial_executor` (MTA COM thread). A failure while recording moves to error, releases the session automatically, and is reported to the listener as `async_error`. When the session reports its source closed, the recording finishes normally on the executor (recording → stopping → idle, file finalized, `EndReason::kSourceClosed`); a close during `starting` is deferred until the start completes. A `FinishedListener` gets every finalized recording (stopped or closed) after the state is idle, outside the lock. The listener runs under the state lock, so it must not call back into the controller.
- `ui_dispatcher.h` + `window_ui_dispatcher`: channel replies and events must be sent on the UI thread, so they are posted as a private message to the Flutter top-level window. **The root HWND is resolved on every `Post`, not at registration:** the runner calls `RegisterPlugins` before parenting the Flutter view into its window. Caching it early silently dropped all replies, so Dart awaited forever and the recording never stopped.
- Events on `desktop_screen_recorder/states`: every state change sends the state name, and every finalized recording a result map (with `endReason`). An async failure additionally sends a stream error with the error code.

Every new `.cpp`/`.h` must be added to `PLUGIN_SOURCES` in `windows/CMakeLists.txt`, and new tests to the test executable there. Hardware H.264 is not guaranteed, so fall back to the software encoder.

## Notes

- The plugin and its tests compile as **C++20** (`apply_plugin_settings` in `windows/CMakeLists.txt`). In C++17 mode C++/WinRT includes `<experimental/coroutine>`, which MSVC 14.5x rejects. The same function defines `NOMINMAX` and links the system libraries (D3D11, DXGI, WinRT, Media Foundation). Include `<mfidl.h>` before `<mfreadwrite.h>`. The example's `apply_standard_settings` adds `/W4 /WX`, so warnings fail the build.
- After `flutter test integration_test` the example build directory is configured for the test entry point, and building only the test target with cmake then fails in `flutter_assemble` (`build/test/listener_0.dart` not found). Run `flutter build windows --debug` in `example/` first.
- `windows/CMakeLists.txt` sets `CMAKE_POLICY_VERSION_MINIMUM 3.5` before fetching googletest 1.11.0; this is needed for newer CMake versions — keep it.
- `example/analysis_options.yaml` excludes `build/` and the platform directories from analysis.
