import 'package:flutter_test/flutter_test.dart';
import 'package:desktop_screen_recorder/desktop_screen_recorder.dart';
import 'package:desktop_screen_recorder/desktop_screen_recorder_platform_interface.dart';
import 'package:desktop_screen_recorder/desktop_screen_recorder_method_channel.dart';
import 'package:plugin_platform_interface/plugin_platform_interface.dart';

const _monitor = Monitor(
  id: r'\\.\DISPLAY1',
  name: 'Dell U2720Q',
  x: 0,
  y: 0,
  width: 3840,
  height: 2160,
  isPrimary: true,
);

class MockDesktopScreenRecorderPlatform
    with MockPlatformInterfaceMixin
    implements DesktopScreenRecorderPlatform {
  final startCalls = <RecordingOptions>[];

  @override
  Future<List<Monitor>> getMonitors() async => const [_monitor];

  @override
  Future<void> startRecording(RecordingOptions options) async {
    startCalls.add(options);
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

Matcher _throwsCode(RecorderErrorCode code) =>
    throwsA(isA<RecorderException>().having((e) => e.code, 'code', code));

void main() {
  final DesktopScreenRecorderPlatform initialPlatform = DesktopScreenRecorderPlatform.instance;

  test('$MethodChannelDesktopScreenRecorder is the default instance', () {
    expect(initialPlatform, isInstanceOf<MethodChannelDesktopScreenRecorder>());
  });

  group('RecordingOptions', () {
    test('has defaults matching 0.1.0 behavior', () {
      const options = RecordingOptions(outputPath: 'a.mp4');
      expect(options.fps, 30);
      expect(options.monitorId, isNull);
      expect(options.showCursor, isTrue);
      expect(options.showBorder, isTrue);
      expect(options.quality, VideoQuality.medium);
      expect(options.hardwareEncoder, isFalse);
    });

    test('copyWith replaces only the given fields', () {
      const options = RecordingOptions(outputPath: 'a.mp4', monitorId: 'm');
      final copy = options.copyWith(fps: 60, quality: VideoQuality.high);
      expect(
        copy,
        const RecordingOptions(
          outputPath: 'a.mp4',
          fps: 60,
          monitorId: 'm',
          quality: VideoQuality.high,
        ),
      );
      expect(options.copyWith(), options);
    });
  });

  group('with mock platform', () {
    late DesktopScreenRecorder recorder;
    late MockDesktopScreenRecorderPlatform fakePlatform;

    setUp(() {
      fakePlatform = MockDesktopScreenRecorderPlatform();
      DesktopScreenRecorderPlatform.instance = fakePlatform;
      recorder = DesktopScreenRecorder();
    });

    test('startRecording forwards the options unchanged', () async {
      const options = RecordingOptions(
        outputPath: r'C:\v\a.MP4',
        fps: 24,
        monitorId: r'\\.\DISPLAY2',
        showCursor: false,
        showBorder: false,
        quality: VideoQuality.low,
        hardwareEncoder: true,
      );
      await recorder.startRecording(options);
      expect(fakePlatform.startCalls.single, options);
    });

    for (final path in ['', '   ', r'C:\v\a.avi', r'C:\v\a']) {
      test('startRecording rejects output path "$path"', () async {
        await expectLater(
          recorder.startRecording(RecordingOptions(outputPath: path)),
          _throwsCode(RecorderErrorCode.invalidOutputPath),
        );
        expect(fakePlatform.startCalls, isEmpty);
      });
    }

    for (final fps in [0, 25, 120]) {
      test('startRecording rejects fps $fps', () async {
        await expectLater(
          recorder.startRecording(RecordingOptions(outputPath: 'a.mp4', fps: fps)),
          _throwsCode(RecorderErrorCode.invalidFps),
        );
        expect(fakePlatform.startCalls, isEmpty);
      });
    }

    for (final id in ['', '  ']) {
      test('startRecording rejects monitor id "$id"', () async {
        await expectLater(
          recorder.startRecording(RecordingOptions(outputPath: 'a.mp4', monitorId: id)),
          _throwsCode(RecorderErrorCode.monitorNotFound),
        );
        expect(fakePlatform.startCalls, isEmpty);
      });
    }

    test('getMonitors, stopRecording, getState and states delegate to the platform', () async {
      expect(await recorder.getMonitors(), const [_monitor]);
      expect((await recorder.stopRecording()).width, 100);
      expect(await recorder.getState(), RecordingState.idle);
      expect(await recorder.states.first, RecordingState.idle);
    });
  });
}
