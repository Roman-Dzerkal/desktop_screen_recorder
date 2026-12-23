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

const _microphone = AudioDevice(id: 'mic-1', name: 'USB Mic', isDefault: true);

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
  final screenshotCalls = <ScreenshotOptions>[];
  final calls = <String>[];

  @override
  Future<RecorderCapabilities> getCapabilities() async =>
      const RecorderCapabilities(systemPicker: true);

  @override
  Future<List<AudioDevice>> getAudioDevices() async => const [_microphone];

  @override
  Future<bool> hasScreenRecordingPermission() async {
    calls.add('hasPermission');
    return false;
  }

  @override
  Future<bool> requestScreenRecordingPermission() async {
    calls.add('requestPermission');
    return true;
  }

  @override
  Future<void> pauseRecording() async => calls.add('pause');

  @override
  Future<void> resumeRecording() async => calls.add('resume');

  @override
  Future<Screenshot> takeScreenshot(ScreenshotOptions options) async {
    screenshotCalls.add(options);
    return const Screenshot(path: 'a.png', width: 10, height: 20);
  }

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
      expect(
          const SystemPickerSource().toMap(), {'type': 'systemPicker', 'reuseSelection': false});
      expect(const SystemPickerSource(reuseSelection: true).toMap(),
          {'type': 'systemPicker', 'reuseSelection': true});
    });

    test('compares by value', () {
      expect(const RegionSource(x: 0, y: 0, width: 2, height: 2),
          const RegionSource(x: 0, y: 0, width: 2, height: 2));
      expect(const WindowSource(1) == const WindowSource(2), isFalse);
      expect(
          const SystemPickerSource() == const SystemPickerSource(reuseSelection: true), isFalse);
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

    test('startRecording accepts the system picker', () async {
      const options = RecordingOptions(outputPath: 'a.mp4', source: SystemPickerSource());
      await recorder.startRecording(options);
      expect(fakePlatform.startCalls, const [options]);
    });

    test('queries and streams delegate to the platform', () async {
      expect(await recorder.getCapabilities(), const RecorderCapabilities(systemPicker: true));
      expect(await recorder.getMonitors(), const [_monitor]);
      expect(await recorder.getWindows(), const [_window]);
      expect(await recorder.stopRecording(), _result);
      expect(await recorder.getState(), RecordingState.idle);
      expect(await recorder.states.first, RecordingState.idle);
      expect(await recorder.finishedRecordings.first, _result);
    });

    test('permission calls delegate to the platform', () async {
      expect(await recorder.hasScreenRecordingPermission(), isFalse);
      expect(await recorder.requestScreenRecordingPermission(), isTrue);
      expect(fakePlatform.calls, ['hasPermission', 'requestPermission']);
    });
  });

  group('AudioOptions and screenshots', () {
    test('serialize for the platform channel', () {
      expect(
        const AudioOptions(
          systemAudio: true,
          microphone: MicrophoneSource.device('mic-1'),
          separateAudioPath: r'C:\v\a.wav',
        ).toMap(),
        {
          'systemAudio': true,
          'microphone': {'deviceId': 'mic-1'},
          'separateAudioPath': r'C:\v\a.wav',
        },
      );
      expect(const AudioOptions(microphone: MicrophoneSource.defaultDevice()).toMap(), {
        'systemAudio': false,
        'microphone': {'deviceId': null},
        'separateAudioPath': null,
      });
      expect(const ScreenshotDestination.file('a.png').toMap(), {'type': 'file', 'path': 'a.png'});
      expect(const ScreenshotDestination.clipboard().toMap(), {'type': 'clipboard'});
    });

    test('ScreenshotOptions defaults', () {
      const options = ScreenshotOptions(destination: ScreenshotDestination.clipboard());
      expect(options.source, const MonitorSource());
      expect(options.format, ImageFormat.png);
      expect(options.quality, 90);
      expect(options.showCursor, isTrue);
      expect(options.resolution, VideoResolution.original);
      expect(options.copyWith(quality: 50).quality, 50);
    });
  });

  group('audio, pause and screenshots with mock platform', () {
    late DesktopScreenRecorder recorder;
    late MockDesktopScreenRecorderPlatform fakePlatform;

    setUp(() {
      fakePlatform = MockDesktopScreenRecorderPlatform();
      DesktopScreenRecorderPlatform.instance = fakePlatform;
      recorder = DesktopScreenRecorder();
    });

    Future<void> expectRecordingRejected(AudioOptions audio, RecorderErrorCode code) async {
      await expectLater(
        recorder.startRecording(RecordingOptions(outputPath: r'C:\v\a.mp4', audio: audio)),
        _throwsCode(code),
      );
      expect(fakePlatform.startCalls, isEmpty);
    }

    test('startRecording forwards valid audio options', () async {
      for (final path in [null, r'C:\v\a.m4a', r'C:\v\a.WAV']) {
        final audio = AudioOptions(systemAudio: true, separateAudioPath: path);
        await recorder.startRecording(RecordingOptions(outputPath: r'C:\v\a.mp4', audio: audio));
        expect(fakePlatform.startCalls.last.audio, audio);
      }
    });

    test('audio without a source is audioUnavailable', () async {
      await expectRecordingRejected(const AudioOptions(), RecorderErrorCode.audioUnavailable);
    });

    test('an empty microphone id is audioDeviceNotFound', () async {
      await expectRecordingRejected(
        const AudioOptions(microphone: MicrophoneSource.device(' ')),
        RecorderErrorCode.audioDeviceNotFound,
      );
    });

    for (final path in ['', r'C:\v\a.mp3', r'C:\v\a', r'C:\v\A.MP4']) {
      test('separate audio path "$path" is invalidOutputPath', () async {
        await expectRecordingRejected(
          AudioOptions(systemAudio: true, separateAudioPath: path),
          RecorderErrorCode.invalidOutputPath,
        );
      });
    }

    test('pause, resume and audio devices delegate to the platform', () async {
      await recorder.pauseRecording();
      await recorder.resumeRecording();
      expect(fakePlatform.calls, ['pause', 'resume']);
      expect(await recorder.getAudioDevices(), const [_microphone]);
    });

    test('takeScreenshot forwards valid options', () async {
      const cases = [
        ScreenshotOptions(destination: ScreenshotDestination.file(r'C:\s\a.png')),
        ScreenshotOptions(
            destination: ScreenshotDestination.file(r'C:\s\a.JPEG'), format: ImageFormat.jpeg),
        ScreenshotOptions(
            destination: ScreenshotDestination.file(r'C:\s\a.jpg'), format: ImageFormat.jpeg),
        ScreenshotOptions(
            destination: ScreenshotDestination.file(r'C:\s\a.webp'),
            format: ImageFormat.webp,
            quality: 1),
        ScreenshotOptions(
          destination: ScreenshotDestination.clipboard(),
          format: ImageFormat.webp,
          source: WindowSource(7),
        ),
      ];
      for (final options in cases) {
        expect(await recorder.takeScreenshot(options),
            const Screenshot(path: 'a.png', width: 10, height: 20));
      }
      expect(fakePlatform.screenshotCalls, cases);
    });

    Future<void> expectScreenshotRejected(ScreenshotOptions options, RecorderErrorCode code) async {
      await expectLater(recorder.takeScreenshot(options), _throwsCode(code));
      expect(fakePlatform.screenshotCalls, isEmpty);
    }

    test('takeScreenshot rejects a mismatched extension', () async {
      await expectScreenshotRejected(
        const ScreenshotOptions(
            destination: ScreenshotDestination.file(r'C:\s\a.jpg'), format: ImageFormat.png),
        RecorderErrorCode.invalidImageFormat,
      );
      await expectScreenshotRejected(
        const ScreenshotOptions(destination: ScreenshotDestination.file(r'C:\s\png')),
        RecorderErrorCode.invalidImageFormat,
      );
    });

    for (final quality in [0, 101]) {
      test('takeScreenshot rejects quality $quality', () async {
        await expectScreenshotRejected(
          ScreenshotOptions(destination: const ScreenshotDestination.clipboard(), quality: quality),
          RecorderErrorCode.invalidImageFormat,
        );
      });
    }

    test('takeScreenshot rejects an empty path and invalid sources', () async {
      await expectScreenshotRejected(
        const ScreenshotOptions(destination: ScreenshotDestination.file(' ')),
        RecorderErrorCode.invalidOutputPath,
      );
      await expectScreenshotRejected(
        const ScreenshotOptions(
            destination: ScreenshotDestination.clipboard(), source: WindowSource(0)),
        RecorderErrorCode.windowNotFound,
      );
      await expectScreenshotRejected(
        const ScreenshotOptions(
          destination: ScreenshotDestination.clipboard(),
          source: RegionSource(x: 0, y: 0, width: 1, height: 1),
        ),
        RecorderErrorCode.invalidRegion,
      );
    });
  });
}
