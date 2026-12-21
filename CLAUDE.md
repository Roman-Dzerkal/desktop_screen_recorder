# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project status (read first)

This is a Flutter desktop plugin (`desktop_screen_recorder`, Windows/Linux/macOS) reconstructed from the pub.dev v0.0.1 archive (git tag `v0.0.1`). See [RECOVERY.md](RECOVERY.md):

- The code is still the stock `flutter create --template=plugin` scaffold. The only method implemented on any platform is `getPlatformVersion`. **No screen recording exists yet.**
- README feature claims (MP4/H.264 capture, low CPU, etc.) are aspirational, not implemented.
- Planned next milestone: Windows MVP v0.1.0 (MP4/H.264 capture + encoding).
- Do not publish the development branch to pub.dev as a working recorder until the implementation and tests are complete.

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

Native unit tests (Google Test, Windows and Linux only) are compiled only when the **example** app is built — the plugin CMake files gate them on `include_desktop_screen_recorder_tests`, which the example sets. Build the example first (`cd example && flutter build windows --debug`), then run the generated `desktop_screen_recorder_test` binary from the example's `build/.../plugins/desktop_screen_recorder/` output directory (or from the generated Visual Studio solution on Windows).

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

## Notes

- `windows/CMakeLists.txt` sets `CMAKE_POLICY_VERSION_MINIMUM 3.5` before fetching googletest 1.11.0; this is needed for newer CMake versions — keep it.
- `example/analysis_options.yaml` excludes `build/` and the platform directories from analysis.
