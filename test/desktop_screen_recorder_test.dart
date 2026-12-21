import 'package:flutter_test/flutter_test.dart';
import 'package:desktop_screen_recorder/desktop_screen_recorder.dart';
import 'package:desktop_screen_recorder/desktop_screen_recorder_platform_interface.dart';
import 'package:desktop_screen_recorder/desktop_screen_recorder_method_channel.dart';
import 'package:plugin_platform_interface/plugin_platform_interface.dart';

class MockDesktopScreenRecorderPlatform
    with MockPlatformInterfaceMixin
    implements DesktopScreenRecorderPlatform {
  final startCalls = <({String outputPath, int fps})>[];

  @override
  Future<String?> getPlatformVersion() => Future.value('42');

  @override
  Future<void> startRecording({required String outputPath, required int fps}) async {
    startCalls.add((outputPath: outputPath, fps: fps));
  }

  @override
  Future<RecordingResult> stopRecording() async => const RecordingResult(
        path: 'a.mp4',
        duration: Duration(seconds: 1),
        width: 100,
        height: 50,
      );

  @override
  Future<RecordingState> getState() async => RecordingState.idle;

  @override
  Stream<RecordingState> get states => Stream.value(RecordingState.idle);
}

void main() {
  final DesktopScreenRecorderPlatform initialPlatform = DesktopScreenRecorderPlatform.instance;

  test('$MethodChannelDesktopScreenRecorder is the default instance', () {
    expect(initialPlatform, isInstanceOf<MethodChannelDesktopScreenRecorder>());
  });

  group('with mock platform', () {
    late DesktopScreenRecorder recorder;
    late MockDesktopScreenRecorderPlatform fakePlatform;

    setUp(() {
      fakePlatform = MockDesktopScreenRecorderPlatform();
      DesktopScreenRecorderPlatform.instance = fakePlatform;
      recorder = DesktopScreenRecorder();
    });

    test('getPlatformVersion', () async {
      expect(await recorder.getPlatformVersion(), '42');
    });

    test('startRecording forwards arguments with default fps 30', () async {
      await recorder.startRecording(outputPath: r'C:\v\a.MP4');
      expect(fakePlatform.startCalls.single, (outputPath: r'C:\v\a.MP4', fps: 30));
    });

    for (final path in ['', '   ', r'C:\v\a.avi', r'C:\v\a']) {
      test('startRecording rejects output path "$path"', () async {
        await expectLater(
          recorder.startRecording(outputPath: path),
          throwsA(isA<RecorderException>()
              .having((e) => e.code, 'code', RecorderErrorCode.invalidOutputPath)),
        );
        expect(fakePlatform.startCalls, isEmpty);
      });
    }

    for (final fps in [0, 25, 120]) {
      test('startRecording rejects fps $fps', () async {
        await expectLater(
          recorder.startRecording(outputPath: 'a.mp4', fps: fps),
          throwsA(isA<RecorderException>()
              .having((e) => e.code, 'code', RecorderErrorCode.invalidFps)),
        );
        expect(fakePlatform.startCalls, isEmpty);
      });
    }

    test('stopRecording, getState and states delegate to the platform', () async {
      expect((await recorder.stopRecording()).width, 100);
      expect(await recorder.getState(), RecordingState.idle);
      expect(await recorder.states.first, RecordingState.idle);
    });
  });
}
