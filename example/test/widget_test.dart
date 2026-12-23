import 'dart:async';

import 'package:desktop_screen_recorder/desktop_screen_recorder.dart';
import 'package:desktop_screen_recorder/desktop_screen_recorder_platform_interface.dart';
import 'package:desktop_screen_recorder_example/main.dart';
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:plugin_platform_interface/plugin_platform_interface.dart';

const _result = RecordingResult(
  path: r'C:\Videos\recording.mp4',
  duration: Duration(seconds: 3),
  width: 1920,
  height: 1080,
);

const _windowsCapabilities = RecorderCapabilities(
  monitors: true,
  windows: true,
  regions: true,
  audio: true,
  screenshots: true,
  hardwareEncoder: true,
);

/// A Wayland session on Linux.
const _waylandCapabilities = RecorderCapabilities(regions: true, systemPicker: true);

class FakeRecorderPlatform
    with MockPlatformInterfaceMixin
    implements DesktopScreenRecorderPlatform {
  FakeRecorderPlatform({this.capabilities = _windowsCapabilities});

  final RecorderCapabilities capabilities;
  RecorderException? startError;
  final _states = StreamController<RecordingState>.broadcast();
  final _finished = StreamController<RecordingResult>.broadcast();
  RecordingState _state = RecordingState.idle;
  RecordingOptions? started;
  ScreenshotOptions? screenshot;

  void _set(RecordingState state) {
    _state = state;
    _states.add(state);
  }

  /// Simulates the recorded window being closed.
  void closeSource() {
    _set(RecordingState.stopping);
    _set(RecordingState.idle);
    _finished.add(const RecordingResult(
      path: r'C:\Videos\closed.mp4',
      duration: Duration(seconds: 2),
      width: 800,
      height: 600,
      endReason: RecordingEndReason.sourceClosed,
    ));
  }

  @override
  Stream<RecordingState> get states => _states.stream;

  @override
  Stream<RecordingResult> get finishedRecordings => _finished.stream;

  @override
  Future<RecordingState> getState() async => _state;

  @override
  Future<RecorderCapabilities> getCapabilities() async => capabilities;

  @override
  Future<bool> hasScreenRecordingPermission() async => true;

  @override
  Future<bool> requestScreenRecordingPermission() async => true;

  @override
  Future<List<Monitor>> getMonitors() async => const [
        Monitor(
            id: r'\\.\DISPLAY1',
            name: 'Main',
            x: 0,
            y: 0,
            width: 1920,
            height: 1080,
            isPrimary: true),
      ];

  @override
  Future<List<DesktopWindow>> getWindows() async => const [
        DesktopWindow(
          id: 42,
          title: 'Notes',
          processName: 'notes.exe',
          x: 0,
          y: 0,
          width: 800,
          height: 600,
          isMinimized: false,
        ),
      ];

  @override
  Future<void> startRecording(RecordingOptions options) async {
    if (startError case final error?) throw error;
    started = options;
    _set(RecordingState.recording);
  }

  @override
  Future<RecordingResult> stopRecording() async {
    _set(RecordingState.idle);
    final result = RecordingResult(
      path: _result.path,
      duration: _result.duration,
      width: _result.width,
      height: _result.height,
      audioPath: started?.audio?.separateAudioPath,
      encoder: started?.hardwareEncoder == true
          ? const VideoEncoderInfo(isHardware: true, name: 'GPU H.264 Encoder')
          : const VideoEncoderInfo(isHardware: false),
    );
    _finished.add(result);
    return result;
  }

  @override
  Future<List<AudioDevice>> getAudioDevices() async => const [
        AudioDevice(id: '{mic-1}', name: 'Headset', isDefault: true),
        AudioDevice(id: '{mic-2}', name: 'Webcam', isDefault: false),
      ];

  @override
  Future<void> pauseRecording() async => _set(RecordingState.paused);

  @override
  Future<void> resumeRecording() async => _set(RecordingState.recording);

  @override
  Future<Screenshot> takeScreenshot(ScreenshotOptions options) async {
    screenshot = options;
    final destination = options.destination;
    return Screenshot(
      path: destination is FileDestination ? destination.path : null,
      width: 1920,
      height: 1080,
    );
  }
}

Future<FakeRecorderPlatform> _pumpApp(
  WidgetTester tester, {
  RecorderCapabilities capabilities = _windowsCapabilities,
}) async {
  final platform = FakeRecorderPlatform(capabilities: capabilities);
  DesktopScreenRecorderPlatform.instance = platform;
  await tester.binding.setSurfaceSize(const Size(1000, 1400));
  addTearDown(() => tester.binding.setSurfaceSize(null));
  await tester.pumpWidget(const MyApp());
  await tester.pumpAndSettle();
  return platform;
}

Future<void> _tapKey(WidgetTester tester, String key) async {
  await tester.ensureVisible(find.byKey(Key(key)));
  await tester.tap(find.byKey(Key(key)));
  await tester.pumpAndSettle();
}

void main() {
  testWidgets('starts and stops a recording of the primary monitor', (tester) async {
    final platform = await _pumpApp(tester);
    expect(find.text('State: idle'), findsOneWidget);

    await tester.tap(find.text('60'));
    await tester.tap(find.text('720p'));
    await _tapKey(tester, 'start');
    expect(platform.started!.fps, 60);
    expect(platform.started!.source, const MonitorSource());
    expect(platform.started!.resolution, VideoResolution.p720);
    expect(find.text('State: recording'), findsOneWidget);

    await _tapKey(tester, 'stop');
    expect(find.text('State: idle'), findsOneWidget);
    expect(find.text(r'Saved: C:\Videos\recording.mp4'), findsOneWidget);
    expect(find.text('Encoder: software'), findsOneWidget);
  });

  testWidgets('shows the hardware encoder when it was used', (tester) async {
    await _pumpApp(tester);
    await _tapKey(tester, 'hardwareEncoder');
    await _tapKey(tester, 'start');
    await _tapKey(tester, 'stop');
    expect(find.text('Encoder: hardware (GPU H.264 Encoder)'), findsOneWidget);
  });

  testWidgets('records a picked window and shows when it was closed', (tester) async {
    final platform = await _pumpApp(tester);

    await tester.tap(find.text('Window'));
    await tester.pumpAndSettle();
    final start = find.byKey(const Key('start'));
    expect(tester.widget<FilledButton>(start).onPressed, isNull, reason: 'No window is picked yet');

    await _tapKey(tester, 'window');
    await tester.tap(find.text('Notes — notes.exe').last);
    await tester.pumpAndSettle();
    await _tapKey(tester, 'start');
    expect(platform.started!.source, const WindowSource(42));

    platform.closeSource();
    await tester.pumpAndSettle();
    expect(find.text('State: idle'), findsOneWidget);
    expect(find.text(r'Saved: C:\Videos\closed.mp4'), findsOneWidget);
    expect(find.byKey(const Key('sourceClosed')), findsOneWidget);
  });

  testWidgets('records a region typed by the user', (tester) async {
    final platform = await _pumpApp(tester);

    await tester.tap(find.text('Region'));
    await tester.pumpAndSettle();
    await tester.enterText(find.byKey(const Key('region_x')), '100');
    await tester.enterText(find.byKey(const Key('region_width')), '640');
    await tester.enterText(find.byKey(const Key('region_height')), '480');
    await tester.pumpAndSettle();
    await _tapKey(tester, 'start');
    expect(platform.started!.source, const RegionSource(x: 100, y: 0, width: 640, height: 480));
  });

  testWidgets('offers only the system picker and regions on Wayland', (tester) async {
    final platform = await _pumpApp(tester, capabilities: _waylandCapabilities);
    expect(find.text('Window'), findsNothing);
    expect(find.text('Audio'), findsNothing);
    expect(find.text('Screenshot'), findsNothing);

    await _tapKey(tester, 'start');
    expect(platform.started!.source, const SystemPickerSource());
    await _tapKey(tester, 'stop');

    await _tapKey(tester, 'reuseSelection');
    await _tapKey(tester, 'start');
    expect(platform.started!.source, const SystemPickerSource(reuseSelection: true));
    await _tapKey(tester, 'stop');

    await tester.tap(find.text('Region'));
    await tester.pumpAndSettle();
    expect(find.byKey(const Key('monitor')), findsNothing);
    await _tapKey(tester, 'start');
    expect(platform.started!.source, const RegionSource(x: 0, y: 0, width: 1280, height: 720));
  });

  testWidgets('shows no error when the user closes the system dialog', (tester) async {
    final platform = await _pumpApp(tester, capabilities: _waylandCapabilities);
    platform.startError = const RecorderException(RecorderErrorCode.selectionCancelled, '');
    await _tapKey(tester, 'start');
    expect(find.byKey(const Key('error')), findsNothing);
    platform.startError = const RecorderException(RecorderErrorCode.captureUnavailable, '');
    await _tapKey(tester, 'start');
    expect(find.byKey(const Key('error')), findsOneWidget);
  });

  testWidgets('records system audio and a microphone with a separate file', (tester) async {
    final platform = await _pumpApp(tester);

    await _tapKey(tester, 'systemAudio');
    await _tapKey(tester, 'microphone');
    await _tapKey(tester, 'microphoneDevice');
    await tester.tap(find.text('Webcam').last);
    await tester.pumpAndSettle();
    await tester.ensureVisible(find.text('.wav'));
    await tester.tap(find.text('.wav'));
    await tester.pumpAndSettle();
    await _tapKey(tester, 'start');

    final audio = platform.started!.audio!;
    expect(audio.systemAudio, isTrue);
    expect(audio.microphone, const MicrophoneSource.device('{mic-2}'));
    final video = platform.started!.outputPath;
    expect(audio.separateAudioPath, '${video.substring(0, video.length - 4)}.wav');

    await _tapKey(tester, 'stop');
    expect(find.byKey(const Key('audioResult')), findsOneWidget);
  });

  testWidgets('records no audio by default', (tester) async {
    final platform = await _pumpApp(tester);
    await _tapKey(tester, 'start');
    expect(platform.started!.audio, isNull);
  });

  testWidgets('pauses, resumes and stops while paused', (tester) async {
    await _pumpApp(tester);
    final pause = find.byKey(const Key('pause'));
    expect(tester.widget<OutlinedButton>(pause).onPressed, isNull);

    await _tapKey(tester, 'start');
    await _tapKey(tester, 'pause');
    expect(find.text('State: paused'), findsOneWidget);
    expect(find.text('Resume'), findsOneWidget);
    await _tapKey(tester, 'pause');
    expect(find.text('State: recording'), findsOneWidget);
    await _tapKey(tester, 'pause');
    await _tapKey(tester, 'stop');
    expect(find.text('State: idle'), findsOneWidget);
  });

  testWidgets('takes screenshots to a file and to the clipboard', (tester) async {
    final platform = await _pumpApp(tester);

    await tester.ensureVisible(find.text('JPEG'));
    await tester.tap(find.text('JPEG'));
    await tester.pumpAndSettle();
    await _tapKey(tester, 'takeScreenshot');
    expect(platform.screenshot!.format, ImageFormat.jpeg);
    expect(platform.screenshot!.source, const MonitorSource());
    final destination = platform.screenshot!.destination as FileDestination;
    expect(destination.path, endsWith('.jpg'));
    expect(find.textContaining('Screenshot saved:'), findsOneWidget);

    await tester.tap(find.text('Clipboard'));
    await tester.pumpAndSettle();
    await _tapKey(tester, 'takeScreenshot');
    expect(platform.screenshot!.destination, const ScreenshotDestination.clipboard());
    expect(find.textContaining('copied to the clipboard'), findsOneWidget);
  });
}
