import 'package:desktop_screen_recorder/desktop_screen_recorder.dart';
import 'package:desktop_screen_recorder/desktop_screen_recorder_method_channel.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();

  late MethodChannelDesktopScreenRecorder platform;
  const MethodChannel channel = MethodChannel('desktop_screen_recorder');
  const EventChannel stateChannel = EventChannel('desktop_screen_recorder/states');
  final messenger = TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger;
  final calls = <MethodCall>[];

  void mockHandler(Future<Object?> Function(MethodCall call) handler) {
    messenger.setMockMethodCallHandler(channel, (call) {
      calls.add(call);
      return handler(call);
    });
  }

  setUp(() {
    platform = MethodChannelDesktopScreenRecorder();
    calls.clear();
  });

  tearDown(() {
    messenger.setMockMethodCallHandler(channel, null);
    messenger.setMockStreamHandler(stateChannel, null);
  });

  test('startRecording sends all options', () async {
    mockHandler((_) async => null);
    await platform.startRecording(const RecordingOptions(
      outputPath: r'C:\v\a.mp4',
      fps: 60,
      source: MonitorSource(monitorId: r'\\.\DISPLAY2'),
      showCursor: false,
      showBorder: false,
      quality: VideoQuality.high,
      resolution: VideoResolution.p1080,
      hardwareEncoder: true,
    ));
    expect(calls.single.method, 'startRecording');
    expect(calls.single.arguments, {
      'outputPath': r'C:\v\a.mp4',
      'fps': 60,
      'source': {'type': 'monitor', 'monitorId': r'\\.\DISPLAY2'},
      'showCursor': false,
      'showBorder': false,
      'quality': 'high',
      'resolution': 'p1080',
      'hardwareEncoder': true,
      'audio': null,
    });
  });

  test('startRecording defaults to the primary monitor at the original size', () async {
    mockHandler((_) async => null);
    await platform.startRecording(const RecordingOptions(outputPath: 'a.mp4'));
    final args = calls.single.arguments as Map;
    expect(args['source'], {'type': 'monitor', 'monitorId': null});
    expect(args['quality'], 'medium');
    expect(args['resolution'], 'original');
  });

  test('startRecording sends window and region sources', () async {
    mockHandler((_) async => null);
    await platform.startRecording(
        const RecordingOptions(outputPath: 'a.mp4', source: WindowSource(0x7fff12345678)));
    await platform.startRecording(const RecordingOptions(
        outputPath: 'a.mp4', source: RegionSource(x: 10, y: 20, width: 300, height: 200)));
    expect((calls[0].arguments as Map)['source'], {'type': 'window', 'windowId': 0x7fff12345678});
    expect((calls[1].arguments as Map)['source'], {
      'type': 'region',
      'monitorId': null,
      'x': 10,
      'y': 20,
      'width': 300,
      'height': 200,
    });
  });

  test('getCapabilities parses the map; an absent key means false', () async {
    mockHandler((_) async => {'regions': true, 'systemPicker': true, 'windows': false});
    final capabilities = await platform.getCapabilities();
    expect(calls.single.method, 'getCapabilities');
    expect(capabilities, const RecorderCapabilities(regions: true, systemPicker: true));
    expect('$capabilities', 'RecorderCapabilities(regions, systemPicker)');
  });

  test('a cancelled system dialog maps to selectionCancelled', () async {
    mockHandler((_) async => throw PlatformException(code: 'selectionCancelled'));
    await expectLater(
      platform.startRecording(
          const RecordingOptions(outputPath: 'a.mp4', source: SystemPickerSource())),
      throwsA(isA<RecorderException>()
          .having((e) => e.code, 'code', RecorderErrorCode.selectionCancelled)),
    );
  });

  test('a missing permission maps to permissionDenied', () async {
    mockHandler((_) async => throw PlatformException(code: 'permissionDenied'));
    await expectLater(
      platform.startRecording(const RecordingOptions(outputPath: 'a.mp4')),
      throwsA(isA<RecorderException>()
          .having((e) => e.code, 'code', RecorderErrorCode.permissionDenied)),
    );
  });

  test('getWindows parses the window list', () async {
    mockHandler((_) async => [
          {
            'id': 0x10010,
            'title': 'Untitled - Notepad',
            'processName': 'notepad.exe',
            'x': -8,
            'y': 100,
            'width': 1200,
            'height': 800,
            'isMinimized': false,
          },
          {
            'id': 0x20020,
            'title': null,
            'processName': null,
            'x': -32000,
            'y': -32000,
            'width': 160,
            'height': 28,
            'isMinimized': true,
          },
        ]);
    expect(await platform.getWindows(), const [
      DesktopWindow(
        id: 0x10010,
        title: 'Untitled - Notepad',
        processName: 'notepad.exe',
        x: -8,
        y: 100,
        width: 1200,
        height: 800,
        isMinimized: false,
      ),
      DesktopWindow(
        id: 0x20020,
        title: '',
        processName: '',
        x: -32000,
        y: -32000,
        width: 160,
        height: 28,
        isMinimized: true,
      ),
    ]);
    expect(calls.single.method, 'getWindows');
  });

  test('getWindows maps a null reply to an empty list', () async {
    mockHandler((_) async => null);
    expect(await platform.getWindows(), isEmpty);
  });

  for (final code in ['windowNotFound', 'invalidRegion']) {
    test('$code native error is recognized', () async {
      mockHandler((_) async => throw PlatformException(code: code));
      await expectLater(
        platform.startRecording(const RecordingOptions(outputPath: 'a.mp4')),
        throwsA(isA<RecorderException>().having((e) => e.code.name, 'code', code)),
      );
    });
  }

  test('getMonitors parses the monitor list', () async {
    mockHandler((_) async => [
          {
            'id': r'\\.\DISPLAY1',
            'name': 'Dell U2720Q',
            'x': 0,
            'y': 0,
            'width': 3840,
            'height': 2160,
            'isPrimary': true,
          },
          {
            'id': r'\\.\DISPLAY2',
            'name': null,
            'x': -1920,
            'y': 120,
            'width': 1920,
            'height': 1080,
            'isPrimary': false,
          },
        ]);
    expect(await platform.getMonitors(), const [
      Monitor(
        id: r'\\.\DISPLAY1',
        name: 'Dell U2720Q',
        x: 0,
        y: 0,
        width: 3840,
        height: 2160,
        isPrimary: true,
      ),
      Monitor(
        id: r'\\.\DISPLAY2',
        name: '',
        x: -1920,
        y: 120,
        width: 1920,
        height: 1080,
        isPrimary: false,
      ),
    ]);
    expect(calls.single.method, 'getMonitors');
  });

  test('getMonitors maps a null reply to an empty list', () async {
    mockHandler((_) async => null);
    expect(await platform.getMonitors(), isEmpty);
  });

  test('monitorNotFound native error is recognized', () async {
    mockHandler((_) async => throw PlatformException(code: 'monitorNotFound'));
    await expectLater(
      platform.startRecording(
          const RecordingOptions(outputPath: 'a.mp4', source: MonitorSource(monitorId: 'x'))),
      throwsA(isA<RecorderException>()
          .having((e) => e.code, 'code', RecorderErrorCode.monitorNotFound)),
    );
  });

  test('stopRecording parses the result map', () async {
    mockHandler((_) async => {
          'path': r'C:\v\a.mp4',
          'durationMicros': 10000000,
          'width': 1920,
          'height': 1080,
        });
    expect(
      await platform.stopRecording(),
      const RecordingResult(
        path: r'C:\v\a.mp4',
        duration: Duration(seconds: 10),
        width: 1920,
        height: 1080,
      ),
    );
  });

  for (final method in ['hasScreenRecordingPermission', 'requestScreenRecordingPermission']) {
    Future<bool> invoke() => method == 'hasScreenRecordingPermission'
        ? platform.hasScreenRecordingPermission()
        : platform.requestScreenRecordingPermission();

    test('$method returns the native answer', () async {
      mockHandler((_) async => false);
      expect(await invoke(), isFalse);
      mockHandler((_) async => true);
      expect(await invoke(), isTrue);
      expect(calls.map((call) => call.method), [method, method]);
      expect(calls.first.arguments, isNull);
    });

    test('$method is true where the plugin does not implement it', () async {
      // No handler registered -> MissingPluginException, as on Windows and Linux.
      expect(await invoke(), isTrue);
    });

    test('$method converts native errors', () async {
      mockHandler((_) async => throw PlatformException(code: 'captureUnavailable'));
      await expectLater(
        invoke(),
        throwsA(isA<RecorderException>()
            .having((e) => e.code, 'code', RecorderErrorCode.captureUnavailable)),
      );
    });
  }

  test('getState parses the state name', () async {
    mockHandler((_) async => 'recording');
    expect(await platform.getState(), RecordingState.recording);
  });

  test('PlatformException is converted to RecorderException', () async {
    mockHandler((_) async => throw PlatformException(
          code: 'alreadyRecording',
          message: 'busy',
          details: {'hresult': 1},
        ));
    await expectLater(
      platform.startRecording(const RecordingOptions(outputPath: 'a.mp4')),
      throwsA(isA<RecorderException>()
          .having((e) => e.code, 'code', RecorderErrorCode.alreadyRecording)
          .having((e) => e.message, 'message', 'busy')
          .having((e) => e.details, 'details', {'hresult': 1})),
    );
  });

  test('unknown native error code maps to unknown', () async {
    mockHandler((_) async => throw PlatformException(code: 'somethingNew'));
    await expectLater(
      platform.stopRecording(),
      throwsA(isA<RecorderException>().having((e) => e.code, 'code', RecorderErrorCode.unknown)),
    );
  });

  test('missing native implementation maps to unsupportedPlatform', () async {
    // No handler registered -> MissingPluginException.
    await expectLater(
      platform.getState(),
      throwsA(isA<RecorderException>()
          .having((e) => e.code, 'code', RecorderErrorCode.unsupportedPlatform)),
    );
  });

  test('states maps events and errors', () async {
    messenger.setMockStreamHandler(
      stateChannel,
      MockStreamHandler.inline(onListen: (_, sink) {
        sink.success('starting');
        sink.success('recording');
        sink.error(code: 'recordingFailed', message: 'device lost');
        sink.endOfStream();
      }),
    );
    await expectLater(
      platform.states,
      emitsInOrder([
        RecordingState.starting,
        RecordingState.recording,
        emitsError(isA<RecorderException>()
            .having((e) => e.code, 'code', RecorderErrorCode.recordingFailed)),
        emitsDone,
      ]),
    );
  });

  test('finishedRecordings parses result events and ignores states and errors', () async {
    messenger.setMockStreamHandler(
      stateChannel,
      MockStreamHandler.inline(onListen: (_, sink) {
        sink.success('recording');
        sink.error(code: 'recordingFailed');
        sink.success({
          'path': r'C:\v\a.mp4',
          'durationMicros': 2000000,
          'width': 800,
          'height': 600,
          'endReason': 'sourceClosed',
        });
        sink.success('idle');
        sink.success({'path': 'b.mp4', 'durationMicros': 1, 'width': 2, 'height': 2});
        sink.endOfStream();
      }),
    );
    await expectLater(
      platform.finishedRecordings,
      emitsInOrder([
        const RecordingResult(
          path: r'C:\v\a.mp4',
          duration: Duration(seconds: 2),
          width: 800,
          height: 600,
          endReason: RecordingEndReason.sourceClosed,
        ),
        const RecordingResult(
          path: 'b.mp4',
          duration: Duration(microseconds: 1),
          width: 2,
          height: 2,
        ),
        emitsDone,
      ]),
    );
  });

  test('states ignores result events', () async {
    messenger.setMockStreamHandler(
      stateChannel,
      MockStreamHandler.inline(onListen: (_, sink) {
        sink.success('stopping');
        sink.success({'path': 'a.mp4', 'durationMicros': 1, 'width': 2, 'height': 2});
        sink.success('idle');
        sink.endOfStream();
      }),
    );
    await expectLater(
      platform.states,
      emitsInOrder([RecordingState.stopping, RecordingState.idle, emitsDone]),
    );
  });

  test('startRecording sends audio options', () async {
    mockHandler((_) async => null);
    await platform.startRecording(const RecordingOptions(
      outputPath: 'a.mp4',
      audio: AudioOptions(
        systemAudio: true,
        microphone: MicrophoneSource.defaultDevice(),
        separateAudioPath: 'a.m4a',
      ),
    ));
    expect((calls.single.arguments as Map)['audio'], {
      'systemAudio': true,
      'microphone': {'deviceId': null},
      'separateAudioPath': 'a.m4a',
    });
  });

  test('pauseRecording and resumeRecording call the platform', () async {
    mockHandler((_) async => null);
    await platform.pauseRecording();
    await platform.resumeRecording();
    expect(calls.map((c) => c.method), ['pauseRecording', 'resumeRecording']);
  });

  test('pauseRecording maps notPaused errors', () async {
    mockHandler((_) async => throw PlatformException(code: 'notPaused'));
    await expectLater(
      platform.resumeRecording(),
      throwsA(isA<RecorderException>().having((e) => e.code, 'code', RecorderErrorCode.notPaused)),
    );
  });

  test('getAudioDevices parses devices', () async {
    mockHandler((_) async => [
          {'id': 'mic-1', 'name': 'USB Mic', 'isDefault': true},
        ]);
    expect(await platform.getAudioDevices(),
        const [AudioDevice(id: 'mic-1', name: 'USB Mic', isDefault: true)]);
    expect(calls.single.method, 'getAudioDevices');
  });

  test('takeScreenshot sends options and parses the result', () async {
    mockHandler((_) async => {'path': r'C:\s\a.webp', 'width': 640, 'height': 480});
    final shot = await platform.takeScreenshot(const ScreenshotOptions(
      destination: ScreenshotDestination.file(r'C:\s\a.webp'),
      source: WindowSource(7),
      format: ImageFormat.webp,
      quality: 75,
      showCursor: false,
      resolution: VideoResolution.p720,
    ));
    expect(shot, const Screenshot(path: r'C:\s\a.webp', width: 640, height: 480));
    expect(calls.single.method, 'takeScreenshot');
    expect(calls.single.arguments, {
      'source': {'type': 'window', 'windowId': 7},
      'destination': {'type': 'file', 'path': r'C:\s\a.webp'},
      'format': 'webp',
      'quality': 75,
      'showCursor': false,
      'resolution': 'p720',
    });
  });

  test('takeScreenshot to the clipboard has no path', () async {
    mockHandler((_) async => {'path': null, 'width': 1920, 'height': 1080});
    final shot = await platform
        .takeScreenshot(const ScreenshotOptions(destination: ScreenshotDestination.clipboard()));
    expect(shot.path, isNull);
    expect((calls.single.arguments as Map)['destination'], {'type': 'clipboard'});
  });

  test('stopRecording parses audioPath', () async {
    mockHandler((_) async => {
          'path': 'a.mp4',
          'durationMicros': 1000000,
          'width': 2,
          'height': 2,
          'endReason': 'stopRequested',
          'audioPath': 'a.wav',
        });
    expect((await platform.stopRecording()).audioPath, 'a.wav');
  });

  test('stopRecording parses the encoder', () async {
    mockHandler((_) async => {
          'path': 'a.mp4',
          'durationMicros': 1000000,
          'width': 2,
          'height': 2,
          'encoder': {'hardware': true, 'name': 'NVIDIA H.264 Encoder MFT'},
        });
    expect((await platform.stopRecording()).encoder,
        const VideoEncoderInfo(isHardware: true, name: 'NVIDIA H.264 Encoder MFT'));
  });

  test('a result without an encoder has none', () async {
    mockHandler((_) async => {'path': 'a.mp4', 'durationMicros': 1, 'width': 2, 'height': 2});
    expect((await platform.stopRecording()).encoder, isNull);
  });

  test('an encoder without a name is software or hardware only', () {
    expect(VideoEncoderInfo.fromMap(const {'hardware': false}),
        const VideoEncoderInfo(isHardware: false));
    expect(const VideoEncoderInfo(isHardware: false).toString(), 'VideoEncoderInfo(software)');
  });
}
