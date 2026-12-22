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

const _window = DesktopWindow(
  id: 0x1234,
  title: 'Untitled - Notepad',
  processName: 'notepad.exe',
  x: 10,
  y: 20,
  width: 800,
  height: 600,
  isMinimized: false,
);

const _result = RecordingResult(
  path: 'a.mp4',
  duration: Duration(seconds: 1),
  width: 100,
  height: 50,
  endReason: RecordingEndReason.sourceClosed,
);

class MockDesktopScreenRecorderPlatform
    with MockPlatformInterfaceMixin
    implements DesktopScreenRecorderPlatform {
  final startCalls = <RecordingOptions>[];

  @override
  Future<List<Monitor>> getMonitors() async => const [_monitor];

  @override
  Future<List<DesktopWindow>> getWindows() async => const [_window];

  @override
  Future<void> startRecording(RecordingOptions options) async {
    startCalls.add(options);
  }

  @override
  Future<RecordingResult> stopRecording() async => _result;

  @override
  Future<RecordingState> getState() async => RecordingState.idle;

  @override
  Stream<RecordingState> get states => Stream.value(RecordingState.idle);

  @override
  Stream<RecordingResult> get finishedRecordings => Stream.value(_result);
}

Matcher _throwsCode(RecorderErrorCode code) =>
    throwsA(isA<RecorderException>().having((e) => e.code, 'code', code));

void main() {
  final DesktopScreenRecorderPlatform initialPlatform = DesktopScreenRecorderPlatform.instance;

  test('$MethodChannelDesktopScreenRecorder is the default instance', () {
    expect(initialPlatform, isInstanceOf<MethodChannelDesktopScreenRecorder>());
  });

  group('RecordingOptions', () {
    test('has defaults matching 0.2.0 behavior', () {
      const options = RecordingOptions(outputPath: 'a.mp4');
      expect(options.fps, 30);
      expect(options.source, const MonitorSource());
      expect(options.showCursor, isTrue);
      expect(options.showBorder, isTrue);
      expect(options.quality, VideoQuality.medium);
      expect(options.resolution, VideoResolution.original);
      expect(options.hardwareEncoder, isFalse);
    });

    test('deprecated monitorId maps to a MonitorSource', () {
      // ignore: deprecated_member_use_from_same_package
      const options = RecordingOptions(outputPath: 'a.mp4', monitorId: 'm');
      expect(options.source, const MonitorSource(monitorId: 'm'));
      expect(options,
          const RecordingOptions(outputPath: 'a.mp4', source: MonitorSource(monitorId: 'm')));
      // ignore: deprecated_member_use_from_same_package
      expect(options.monitorId, 'm');
      // ignore: deprecated_member_use_from_same_package
      expect(
          const RecordingOptions(outputPath: 'a.mp4', source: WindowSource(1)).monitorId, isNull);
    });

    test('copyWith replaces only the given fields', () {
      const options = RecordingOptions(outputPath: 'a.mp4', source: WindowSource(7));
      final copy = options.copyWith(fps: 60, resolution: VideoResolution.p720);
      expect(
        copy,
        const RecordingOptions(
          outputPath: 'a.mp4',
          fps: 60,
          source: WindowSource(7),
          resolution: VideoResolution.p720,
        ),
      );
      expect(options.copyWith(), options);
    });
  });

  group('CaptureSource', () {
    test('serializes for the platform channel', () {
      expect(const MonitorSource().toMap(), {'type': 'monitor', 'monitorId': null});
      expect(const WindowSource(42).toMap(), {'type': 'window', 'windowId': 42});
      expect(
        const RegionSource(monitorId: 'm', x: 1, y: 2, width: 30, height: 40).toMap(),
        {'type': 'region', 'monitorId': 'm', 'x': 1, 'y': 2, 'width': 30, 'height': 40},
      );
    });

    test('compares by value', () {
      expect(const RegionSource(x: 0, y: 0, width: 2, height: 2),
          const RegionSource(x: 0, y: 0, width: 2, height: 2));
      expect(const WindowSource(1) == const WindowSource(2), isFalse);
      expect(const MonitorSource() == const WindowSource(0), isFalse);
    });
  });

  test('VideoResolution limits', () {
    expect(VideoResolution.original.maxLongSide, 0);
    expect(VideoResolution.p1080.maxLongSide, 1920);
    expect(VideoResolution.p1080.maxShortSide, 1080);
  });

  group('with mock platform', () {
    late DesktopScreenRecorder recorder;
    late MockDesktopScreenRecorderPlatform fakePlatform;

    setUp(() {
      fakePlatform = MockDesktopScreenRecorderPlatform();
      DesktopScreenRecorderPlatform.instance = fakePlatform;
      recorder = DesktopScreenRecorder();
    });

    Future<void> expectRejected(RecordingOptions options, RecorderErrorCode code) async {
      await expectLater(recorder.startRecording(options), _throwsCode(code));
      expect(fakePlatform.startCalls, isEmpty);
    }

    test('startRecording forwards the options unchanged', () async {
      const options = RecordingOptions(
        outputPath: r'C:\v\a.MP4',
        fps: 24,
        source: RegionSource(monitorId: r'\\.\DISPLAY2', x: 0, y: 0, width: 640, height: 480),
        showCursor: false,
        showBorder: false,
        quality: VideoQuality.low,
        resolution: VideoResolution.p1440,
        hardwareEncoder: true,
      );
      await recorder.startRecording(options);
      expect(fakePlatform.startCalls.single, options);
    });

    for (final path in ['', '   ', r'C:\v\a.avi', r'C:\v\a']) {
      test('startRecording rejects output path "$path"', () async {
        await expectRejected(
            RecordingOptions(outputPath: path), RecorderErrorCode.invalidOutputPath);
      });
    }

    for (final fps in [0, 25, 120]) {
      test('startRecording rejects fps $fps', () async {
        await expectRejected(
            RecordingOptions(outputPath: 'a.mp4', fps: fps), RecorderErrorCode.invalidFps);
      });
    }

    for (final id in ['', '  ']) {
      test('startRecording rejects monitor id "$id"', () async {
        await expectRejected(
          RecordingOptions(outputPath: 'a.mp4', source: MonitorSource(monitorId: id)),
          RecorderErrorCode.monitorNotFound,
        );
      });

      test('startRecording rejects region monitor id "$id"', () async {
        await expectRejected(
          RecordingOptions(
            outputPath: 'a.mp4',
            source: RegionSource(monitorId: id, x: 0, y: 0, width: 10, height: 10),
          ),
          RecorderErrorCode.monitorNotFound,
        );
      });
    }

    test('startRecording rejects window id 0', () async {
      await expectRejected(
        const RecordingOptions(outputPath: 'a.mp4', source: WindowSource(0)),
        RecorderErrorCode.windowNotFound,
      );
    });

    for (final region in const [
      RegionSource(x: -1, y: 0, width: 10, height: 10),
      RegionSource(x: 0, y: -1, width: 10, height: 10),
      RegionSource(x: 0, y: 0, width: 0, height: 10),
      RegionSource(x: 0, y: 0, width: 10, height: 1),
    ]) {
      test('startRecording rejects $region', () async {
        await expectRejected(
          RecordingOptions(outputPath: 'a.mp4', source: region),
          RecorderErrorCode.invalidRegion,
        );
      });
    }

    test('startRecording accepts the smallest region', () async {
      await recorder.startRecording(const RecordingOptions(
          outputPath: 'a.mp4', source: RegionSource(x: 0, y: 0, width: 2, height: 2)));
      expect(fakePlatform.startCalls, hasLength(1));
    });

    test('queries and streams delegate to the platform', () async {
      expect(await recorder.getMonitors(), const [_monitor]);
      expect(await recorder.getWindows(), const [_window]);
      expect(await recorder.stopRecording(), _result);
      expect(await recorder.getState(), RecordingState.idle);
      expect(await recorder.states.first, RecordingState.idle);
      expect(await recorder.finishedRecordings.first, _result);
    });
  });
}
