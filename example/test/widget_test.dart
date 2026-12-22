import 'dart:async';

import 'package:desktop_screen_recorder/desktop_screen_recorder.dart';
import 'package:desktop_screen_recorder/desktop_screen_recorder_platform_interface.dart';
import 'package:desktop_screen_recorder_example/main.dart';
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:plugin_platform_interface/plugin_platform_interface.dart';

class FakeRecorderPlatform
    with MockPlatformInterfaceMixin
    implements DesktopScreenRecorderPlatform {
  final _states = StreamController<RecordingState>.broadcast();
  RecordingState _state = RecordingState.idle;
  int? startedFps;

  void _set(RecordingState state) {
    _state = state;
    _states.add(state);
  }

  @override
  Stream<RecordingState> get states => _states.stream;

  @override
  Future<RecordingState> getState() async => _state;

  @override
  Future<List<Monitor>> getMonitors() async => const [];

  @override
  Future<List<DesktopWindow>> getWindows() async => const [];

  @override
  Stream<RecordingResult> get finishedRecordings => const Stream.empty();

  @override
  Future<void> startRecording(RecordingOptions options) async {
    startedFps = options.fps;
    _set(RecordingState.recording);
  }

  @override
  Future<RecordingResult> stopRecording() async {
    _set(RecordingState.idle);
    return const RecordingResult(
      path: r'C:\Videos\recording.mp4',
      duration: Duration(seconds: 3),
      width: 1920,
      height: 1080,
    );
  }
}

void main() {
  testWidgets('starts and stops a recording', (tester) async {
    final platform = FakeRecorderPlatform();
    DesktopScreenRecorderPlatform.instance = platform;

    await tester.pumpWidget(const MyApp());
    await tester.pumpAndSettle();
    expect(find.text('State: idle'), findsOneWidget);

    await tester.tap(find.text('60'));
    await tester.ensureVisible(find.byKey(const Key('start')));
    await tester.tap(find.byKey(const Key('start')));
    await tester.pumpAndSettle();
    expect(platform.startedFps, 60);
    expect(find.text('State: recording'), findsOneWidget);

    await tester.ensureVisible(find.byKey(const Key('stop')));
    await tester.tap(find.byKey(const Key('stop')));
    await tester.pumpAndSettle();
    expect(find.text('State: idle'), findsOneWidget);
    expect(find.text(r'Saved: C:\Videos\recording.mp4'), findsOneWidget);
  });
}
