// Records the real screen through the full Flutter -> native pipeline.
//
// Run on Windows: flutter test integration_test -d windows
// Run on Linux, on a virtual X11 screen:
//   DSR_TEST_WM=openbox ../linux/test/run_tests.sh flutter test integration_test -d linux
// Run on macOS: flutter test integration_test -d macos (the app needs the
// Screen Recording permission).

import 'dart:io';

import 'package:desktop_screen_recorder/desktop_screen_recorder.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:integration_test/integration_test.dart';

void main() {
  IntegrationTestWidgetsFlutterBinding.ensureInitialized();

  late Directory directory;

  setUp(() => directory = Directory.systemTemp.createTempSync('dsr_it_'));
  tearDown(() => directory.deleteSync(recursive: true));

  String file(String name, [String? child]) =>
      [directory.path, name, if (child != null) child].join(Platform.pathSeparator);

  // run_tests.sh starts a virtual sound card if pulseaudio is installed.
  final noAudio =
      (Platform.isLinux && !Platform.environment.containsKey('DSR_TEST_PULSE')) || Platform.isMacOS;
  // What macOS does not do yet (0.7.0 is in progress).
  final notYetOnMacOS = Platform.isMacOS;
  final exe = Platform.isWindows ? '.exe' : '';

  testWidgets('records the primary monitor to an MP4 file',
      timeout: const Timeout(Duration(seconds: 30)), (tester) async {
    final recorder = DesktopScreenRecorder();
    final states = <RecordingState>[];
    final subscription = recorder.states.listen(states.add);
    final path = file('recording.mp4');

    expect(await recorder.getState(), RecordingState.idle);
    await recorder.startRecording(RecordingOptions(outputPath: path));
    expect(await recorder.getState(), RecordingState.recording);

    await Future<void>.delayed(const Duration(seconds: 2));
    final result = await recorder.stopRecording();
    await Future<void>.delayed(const Duration(milliseconds: 100));
    await subscription.cancel();

    expect(result.path, path);
    expect(result.duration.inMilliseconds, closeTo(2000, 300));
    expect(result.width, greaterThan(0));
    expect(result.height, greaterThan(0));
    expect(result.encoder?.isHardware, isFalse);
    expect(result.encoder?.name, isNotEmpty);
    expect(File(path).lengthSync(), greaterThan(0));
    expect(states, [
      RecordingState.starting,
      RecordingState.recording,
      RecordingState.stopping,
      RecordingState.idle,
    ]);
    expect(await recorder.getState(), RecordingState.idle);
  });

  testWidgets('tells what the platform can do', (tester) async {
    final capabilities = await DesktopScreenRecorder().getCapabilities();
    // On Linux these tests run on X11, where the monitor is chosen by id.
    expect(capabilities.monitors, isTrue);
    expect(capabilities.systemPicker, isFalse);
    expect(capabilities.windows, !notYetOnMacOS);
    expect(capabilities.regions, !notYetOnMacOS);
    expect(capabilities.audio, !notYetOnMacOS);
    expect(capabilities.screenshots, !notYetOnMacOS);
  });

  testWidgets('lists monitors and records each of them',
      timeout: const Timeout(Duration(seconds: 60)), (tester) async {
    final recorder = DesktopScreenRecorder();
    final monitors = await recorder.getMonitors();

    expect(monitors, isNotEmpty);
    expect(monitors.first.isPrimary, isTrue);
    expect(monitors.where((m) => m.isPrimary), hasLength(1));
    expect(monitors.map((m) => m.id).toSet(), hasLength(monitors.length));

    for (final monitor in monitors) {
      final path = file('monitor_${monitors.indexOf(monitor)}.mp4');
      await recorder.startRecording(
          RecordingOptions(outputPath: path, source: MonitorSource(monitorId: monitor.id)));
      await Future<void>.delayed(const Duration(milliseconds: 500));
      final result = await recorder.stopRecording();

      // Sizes are rounded down to even for H.264.
      expect(result.width, monitor.width & ~1, reason: monitor.id);
      expect(result.height, monitor.height & ~1, reason: monitor.id);
      expect(File(path).lengthSync(), greaterThan(0));
    }
  });

  testWidgets('records without cursor and border', timeout: const Timeout(Duration(seconds: 30)),
      (tester) async {
    final recorder = DesktopScreenRecorder();
    final path = file('no_cursor_no_border.mp4');
    await recorder.startRecording(
      RecordingOptions(outputPath: path, showCursor: false, showBorder: false),
    );
    await Future<void>.delayed(const Duration(milliseconds: 500));
    final result = await recorder.stopRecording();
    expect(result.duration.inMilliseconds, greaterThan(0));
    expect(File(path).lengthSync(), greaterThan(0));
  });

  testWidgets('records at every quality preset', timeout: const Timeout(Duration(seconds: 30)),
      (tester) async {
    final recorder = DesktopScreenRecorder();
    for (final quality in VideoQuality.values) {
      final path = file('quality_${quality.name}.mp4');
      await recorder.startRecording(RecordingOptions(outputPath: path, quality: quality));
      await Future<void>.delayed(const Duration(milliseconds: 500));
      final result = await recorder.stopRecording();
      expect(result.duration.inMilliseconds, greaterThan(0), reason: quality.name);
      expect(File(path).lengthSync(), greaterThan(0), reason: quality.name);
    }
  });

  testWidgets('scales the video down to the resolution limit',
      timeout: const Timeout(Duration(seconds: 30)), (tester) async {
    final recorder = DesktopScreenRecorder();
    final primary = (await recorder.getMonitors()).firstWhere((m) => m.isPrimary);
    final path = file('p720.mp4');
    await recorder
        .startRecording(RecordingOptions(outputPath: path, resolution: VideoResolution.p720));
    await Future<void>.delayed(const Duration(milliseconds: 500));
    final result = await recorder.stopRecording();
    final longSide = primary.width > primary.height ? primary.width : primary.height;
    if (longSide > 1280) {
      expect(result.width > result.height ? result.width : result.height, 1280);
    }
    expect(result.width, lessThanOrEqualTo(primary.width));
    expect(result.endReason, RecordingEndReason.stopRequested);
    expect(File(path).lengthSync(), greaterThan(0));
  });

  testWidgets('records a region of the primary monitor',
      skip: notYetOnMacOS, timeout: const Timeout(Duration(seconds: 30)), (tester) async {
    final recorder = DesktopScreenRecorder();
    final primary = (await recorder.getMonitors()).firstWhere((m) => m.isPrimary);
    final path = file('region.mp4');
    await recorder.startRecording(RecordingOptions(
      outputPath: path,
      source: RegionSource(
          monitorId: primary.id, x: primary.width - 641, y: 100, width: 641, height: 361),
    ));
    await Future<void>.delayed(const Duration(milliseconds: 500));
    final result = await recorder.stopRecording();
    expect(result.width, 640);
    expect(result.height, 360);
    expect(File(path).lengthSync(), greaterThan(0));

    await expectLater(
      recorder.startRecording(RecordingOptions(
        outputPath: path,
        source: RegionSource(x: primary.width - 10, y: 0, width: 11, height: 10),
      )),
      throwsA(
          isA<RecorderException>().having((e) => e.code, 'code', RecorderErrorCode.invalidRegion)),
    );
  });

  testWidgets('lists and records the app window',
      skip: notYetOnMacOS, timeout: const Timeout(Duration(seconds: 30)), (tester) async {
    final recorder = DesktopScreenRecorder();
    final windows = await recorder.getWindows();
    expect(windows, isNotEmpty);
    final app = windows.firstWhere(
      (w) => w.processName.toLowerCase() == 'desktop_screen_recorder_example$exe',
    );
    final finished = recorder.finishedRecordings.first;

    final path = file('window.mp4');
    await recorder.startRecording(RecordingOptions(outputPath: path, source: WindowSource(app.id)));
    await Future<void>.delayed(const Duration(milliseconds: 500));
    final result = await recorder.stopRecording();
    expect(result.width, greaterThan(0));
    expect(result.endReason, RecordingEndReason.stopRequested);
    expect(await finished, result);
    expect(File(path).lengthSync(), greaterThan(0));

    await expectLater(
      recorder.startRecording(RecordingOptions(outputPath: path, source: const WindowSource(1))),
      throwsA(
          isA<RecorderException>().having((e) => e.code, 'code', RecorderErrorCode.windowNotFound)),
    );
  });

  testWidgets('records with the hardware encoder allowed',
      timeout: const Timeout(Duration(seconds: 30)), (tester) async {
    final recorder = DesktopScreenRecorder();
    final path = file('hardware.mp4');
    await recorder.startRecording(RecordingOptions(outputPath: path, hardwareEncoder: true));
    await Future<void>.delayed(const Duration(seconds: 1));
    final result = await recorder.stopRecording();
    expect(result.duration.inMilliseconds, closeTo(1000, 300));
    expect(File(path).lengthSync(), greaterThan(0));
    // Hardware when the GPU has a usable H.264 encoder, otherwise the fallback.
    expect(result.encoder, isNotNull);
    expect(result.encoder!.name, isNotEmpty);
  });

  testWidgets('records the system audio',
      skip: noAudio, timeout: const Timeout(Duration(seconds: 30)), (tester) async {
    final recorder = DesktopScreenRecorder();
    final path = file('audio.mp4');
    await recorder.startRecording(RecordingOptions(
      outputPath: path,
      audio: const AudioOptions(systemAudio: true),
    ));
    await Future<void>.delayed(const Duration(seconds: 1));
    final result = await recorder.stopRecording();
    expect(result.duration.inMilliseconds, closeTo(1000, 300));
    expect(result.audioPath, isNull);
    expect(File(path).lengthSync(), greaterThan(0));
  });

  testWidgets('also saves the audio track to a separate file',
      skip: noAudio, timeout: const Timeout(Duration(seconds: 30)), (tester) async {
    final recorder = DesktopScreenRecorder();
    for (final extension in ['m4a', 'wav']) {
      final path = file('separate_$extension.mp4');
      final audioPath = file('separate.$extension');
      await recorder.startRecording(RecordingOptions(
        outputPath: path,
        audio: AudioOptions(systemAudio: true, separateAudioPath: audioPath),
      ));
      await Future<void>.delayed(const Duration(seconds: 1));
      final result = await recorder.stopRecording();
      expect(result.audioPath, audioPath);
      expect(File(path).lengthSync(), greaterThan(0));
      if (extension == 'wav') {
        // 48 kHz stereo 16-bit after a 44-byte header, as long as the video.
        final seconds = (File(audioPath).lengthSync() - 44) / (48000 * 2 * 2);
        expect(seconds * 1000, closeTo(result.duration.inMilliseconds, 100));
      } else {
        expect(File(audioPath).lengthSync(), greaterThan(0));
      }
    }
  });

  testWidgets('lists microphones and records one mixed with the system audio',
      skip: noAudio, timeout: const Timeout(Duration(seconds: 30)), (tester) async {
    final recorder = DesktopScreenRecorder();
    final devices = await recorder.getAudioDevices();
    expect(devices.where((d) => d.isDefault).length, lessThanOrEqualTo(1));
    final path = file('mic.mp4');
    if (devices.isEmpty) {
      await expectLater(
        recorder.startRecording(RecordingOptions(
          outputPath: path,
          audio: const AudioOptions(microphone: MicrophoneSource.defaultDevice()),
        )),
        throwsA(isA<RecorderException>()
            .having((e) => e.code, 'code', RecorderErrorCode.audioDeviceNotFound)),
      );
      return;
    }
    expect(devices.first.id, isNotEmpty);
    await recorder.startRecording(RecordingOptions(
      outputPath: path,
      audio: AudioOptions(systemAudio: true, microphone: MicrophoneSource.device(devices.last.id)),
    ));
    await Future<void>.delayed(const Duration(seconds: 1));
    final result = await recorder.stopRecording();
    expect(result.duration.inMilliseconds, closeTo(1000, 300));
    expect(File(path).lengthSync(), greaterThan(0));

    await expectLater(
      recorder.startRecording(RecordingOptions(
        outputPath: path,
        audio: const AudioOptions(microphone: MicrophoneSource.device('no-such-device')),
      )),
      throwsA(isA<RecorderException>()
          .having((e) => e.code, 'code', RecorderErrorCode.audioDeviceNotFound)),
    );
  });

  testWidgets('takes screenshots of a monitor, a region and the app window',
      skip: notYetOnMacOS, timeout: const Timeout(Duration(seconds: 30)), (tester) async {
    final recorder = DesktopScreenRecorder();
    final primary = (await recorder.getMonitors()).firstWhere((m) => m.isPrimary);
    const signatures = {
      ImageFormat.png: [0x89, 0x50, 0x4E, 0x47],
      ImageFormat.jpeg: [0xFF, 0xD8, 0xFF],
      ImageFormat.webp: [0x52, 0x49, 0x46, 0x46],
    };
    for (final format in ImageFormat.values) {
      final path = file('shot${format.extensions.first}');
      final shot = await recorder.takeScreenshot(ScreenshotOptions(
        destination: ScreenshotDestination.file(path),
        format: format,
        quality: 80,
      ));
      expect(shot.path, path);
      expect(shot.width, primary.width);
      expect(shot.height, primary.height);
      expect(File(path).readAsBytesSync().take(signatures[format]!.length), signatures[format]);
    }

    final region = await recorder.takeScreenshot(ScreenshotOptions(
      destination: ScreenshotDestination.file(file('region.png')),
      source: RegionSource(monitorId: primary.id, x: 0, y: 0, width: 400, height: 300),
    ));
    expect([region.width, region.height], [400, 300]);

    final app = (await recorder.getWindows()).firstWhere(
      (w) => w.processName.toLowerCase() == 'desktop_screen_recorder_example$exe',
    );
    final window = await recorder.takeScreenshot(ScreenshotOptions(
      destination: const ScreenshotDestination.clipboard(),
      source: WindowSource(app.id),
      resolution: VideoResolution.p720,
    ));
    expect(window.path, isNull);
    expect(window.width, inInclusiveRange(2, 1280));
  });

  testWidgets('refuses screenshots while recording',
      skip: notYetOnMacOS, timeout: const Timeout(Duration(seconds: 30)), (tester) async {
    final recorder = DesktopScreenRecorder();
    await recorder.startRecording(RecordingOptions(outputPath: file('a.mp4')));
    await expectLater(
      recorder
          .takeScreenshot(const ScreenshotOptions(destination: ScreenshotDestination.clipboard())),
      throwsA(isA<RecorderException>()
          .having((e) => e.code, 'code', RecorderErrorCode.alreadyRecording)),
    );
    await recorder.stopRecording();
    await expectLater(
      recorder.takeScreenshot(
          ScreenshotOptions(destination: ScreenshotDestination.file(file('missing', 'a.png')))),
      throwsA(isA<RecorderException>()
          .having((e) => e.code, 'code', RecorderErrorCode.fileAccessDenied)),
    );
  });

  testWidgets('pauses and resumes, leaving the paused time out',
      timeout: const Timeout(Duration(seconds: 30)), (tester) async {
    final recorder = DesktopScreenRecorder();
    final path = file('paused.mp4');
    await expectLater(
      recorder.pauseRecording(),
      throwsA(
          isA<RecorderException>().having((e) => e.code, 'code', RecorderErrorCode.notRecording)),
    );
    await recorder.startRecording(RecordingOptions(
      outputPath: path,
      audio: noAudio ? null : const AudioOptions(systemAudio: true),
    ));
    await expectLater(
      recorder.resumeRecording(),
      throwsA(isA<RecorderException>().having((e) => e.code, 'code', RecorderErrorCode.notPaused)),
    );
    await Future<void>.delayed(const Duration(milliseconds: 700));
    await recorder.pauseRecording();
    expect(await recorder.getState(), RecordingState.paused);
    await Future<void>.delayed(const Duration(seconds: 1));
    await recorder.resumeRecording();
    expect(await recorder.getState(), RecordingState.recording);
    await Future<void>.delayed(const Duration(milliseconds: 700));
    await recorder.pauseRecording();
    // A paused recording can be stopped.
    final result = await recorder.stopRecording();
    expect(result.duration.inMilliseconds, closeTo(1400, 300));
    expect(File(path).lengthSync(), greaterThan(0));
    expect(await recorder.getState(), RecordingState.idle);
  });

  testWidgets('reports typed errors', timeout: const Timeout(Duration(seconds: 30)),
      (tester) async {
    final recorder = DesktopScreenRecorder();

    await expectLater(
      recorder.stopRecording(),
      throwsA(
          isA<RecorderException>().having((e) => e.code, 'code', RecorderErrorCode.notRecording)),
    );
    await expectLater(
      recorder.startRecording(RecordingOptions(outputPath: file('missing', 'a.mp4'))),
      throwsA(isA<RecorderException>()
          .having((e) => e.code, 'code', RecorderErrorCode.invalidOutputPath)),
    );
    expect(await recorder.getState(), RecordingState.error);

    await expectLater(
      recorder.startRecording(RecordingOptions(
          outputPath: file('a.mp4'), source: const MonitorSource(monitorId: r'\\.\NO_SUCH'))),
      throwsA(isA<RecorderException>()
          .having((e) => e.code, 'code', RecorderErrorCode.monitorNotFound)),
    );
    expect(await recorder.getState(), RecordingState.error);

    // A new recording is possible after an error.
    await recorder.startRecording(RecordingOptions(outputPath: file('ok.mp4')));
    await recorder.stopRecording();
  });
}
