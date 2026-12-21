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

  test('getPlatformVersion', () async {
    mockHandler((_) async => '42');
    expect(await platform.getPlatformVersion(), '42');
  });

  test('startRecording sends outputPath and fps', () async {
    mockHandler((_) async => null);
    await platform.startRecording(outputPath: r'C:\v\a.mp4', fps: 60);
    expect(calls.single.method, 'startRecording');
    expect(calls.single.arguments, {'outputPath': r'C:\v\a.mp4', 'fps': 60});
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
      platform.startRecording(outputPath: 'a.mp4', fps: 30),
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
}
