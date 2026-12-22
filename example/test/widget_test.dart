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

class FakeRecorderPlatform
    with MockPlatformInterfaceMixin
    implements DesktopScreenRecorderPlatform {
  final _states = StreamController<RecordingState>.broadcast();
  final _finished = StreamController<RecordingResult>.broadcast();
  RecordingState _state = RecordingState.idle;
  RecordingOptions? started;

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
    started = options;
    _set(RecordingState.recording);
  }

  @override
  Future<RecordingResult> stopRecording() async {
    _set(RecordingState.idle);
    _finished.add(_result);
    return _result;
  }

  @override
  Future<List<AudioDevice>> getAudioDevices() async => const [];

  @override
  Future<void> pauseRecording() async => _set(RecordingState.paused);

  @override
  Future<void> resumeRecording() async => _set(RecordingState.recording);

  @override
  Future<Screenshot> takeScreenshot(ScreenshotOptions options) async =>
      const Screenshot(path: null, width: 1920, height: 1080);
}

Future<FakeRecorderPlatform> _pumpApp(WidgetTester tester) async {
  final platform = FakeRecorderPlatform();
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
}
