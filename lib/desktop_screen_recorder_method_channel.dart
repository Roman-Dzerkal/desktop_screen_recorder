import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';

import 'desktop_screen_recorder_platform_interface.dart';
import 'src/enums/recording_state.dart';
import 'src/exceptions/recorder_exception.dart';
import 'src/models/audio_device.dart';
import 'src/models/desktop_window.dart';
import 'src/models/monitor.dart';
import 'src/models/recorder_capabilities.dart';
import 'src/models/recording_options.dart';
import 'src/models/recording_result.dart';
import 'src/models/screenshot.dart';
import 'src/models/screenshot_options.dart';

/// An implementation of [DesktopScreenRecorderPlatform] that uses method channels.
class MethodChannelDesktopScreenRecorder extends DesktopScreenRecorderPlatform {
  /// The method channel used to interact with the native platform.
  @visibleForTesting
  final methodChannel = const MethodChannel('desktop_screen_recorder');

  /// The event channel the native side uses to push state changes.
  ///
  /// Events are state names (`String`) and finished recordings (`Map`);
  /// failures arrive as stream errors (`PlatformException`) and are
  /// converted to [RecorderException].
  @visibleForTesting
  final stateChannel = const EventChannel('desktop_screen_recorder/states');

  Stream<Object?>? _eventStream;
  Stream<RecordingState>? _states;
  Stream<RecordingResult>? _finishedRecordings;

  @override
  Future<RecorderCapabilities> getCapabilities() {
    return _guard(() async {
      final map = await methodChannel.invokeMapMethod<Object?, Object?>('getCapabilities');
      return RecorderCapabilities.fromMap(map ?? const {});
    });
  }

  @override
  Future<bool> hasScreenRecordingPermission() => _permission('hasScreenRecordingPermission');

  @override
  Future<bool> requestScreenRecordingPermission() =>
      _permission('requestScreenRecordingPermission');

  /// Only macOS implements the permission methods: elsewhere the system has
  /// no such permission, so the answer is `true`.
  Future<bool> _permission(String method) {
    return _guard(() async {
      try {
        return await methodChannel.invokeMethod<bool>(method) ?? false;
      } on MissingPluginException {
        return true;
      }
    });
  }

  @override
  Future<List<Monitor>> getMonitors() {
    return _guard(() async {
      final list = await methodChannel.invokeListMethod<Object?>('getMonitors');
      return [
        for (final item in list ?? const <Object?>[])
          Monitor.fromMap(item! as Map<Object?, Object?>),
      ];
    });
  }

  @override
  Future<List<DesktopWindow>> getWindows() {
    return _guard(() async {
      final list = await methodChannel.invokeListMethod<Object?>('getWindows');
      return [
        for (final item in list ?? const <Object?>[])
          DesktopWindow.fromMap(item! as Map<Object?, Object?>),
      ];
    });
  }

  @override
  Future<List<AudioDevice>> getAudioDevices() {
    return _guard(() async {
      final list = await methodChannel.invokeListMethod<Object?>('getAudioDevices');
      return [
        for (final item in list ?? const <Object?>[])
          AudioDevice.fromMap(item! as Map<Object?, Object?>),
      ];
    });
  }

  @override
  Future<void> startRecording(RecordingOptions options) {
    return _guard(() => methodChannel.invokeMethod<void>('startRecording', {
          'outputPath': options.outputPath,
          'fps': options.fps,
          'source': options.source.toMap(),
          'showCursor': options.showCursor,
          'showBorder': options.showBorder,
          'quality': options.quality.name,
          'resolution': options.resolution.name,
          'audio': options.audio?.toMap(),
          'hardwareEncoder': options.hardwareEncoder,
        }));
  }

  @override
  Future<void> pauseRecording() => _guard(() => methodChannel.invokeMethod<void>('pauseRecording'));

  @override
  Future<void> resumeRecording() =>
      _guard(() => methodChannel.invokeMethod<void>('resumeRecording'));

  @override
  Future<RecordingResult> stopRecording() {
    return _guard(() async {
      final map = await methodChannel.invokeMapMethod<Object?, Object?>('stopRecording');
      if (map == null) {
        throw const RecorderException(
          RecorderErrorCode.finalizationFailed,
          'Native stopRecording returned no result.',
        );
      }
      return RecordingResult.fromMap(map);
    });
  }

  @override
  Future<Screenshot> takeScreenshot(ScreenshotOptions options) {
    return _guard(() async {
      final map = await methodChannel.invokeMapMethod<Object?, Object?>('takeScreenshot', {
        'source': options.source.toMap(),
        'destination': options.destination.toMap(),
        'format': options.format.name,
        'quality': options.quality,
        'showCursor': options.showCursor,
        'resolution': options.resolution.name,
      });
      if (map == null) {
        throw const RecorderException(
          RecorderErrorCode.unknown,
          'Native takeScreenshot returned no result.',
        );
      }
      return Screenshot.fromMap(map);
    });
  }

  @override
  Future<RecordingState> getState() {
    return _guard(() async {
      final name = await methodChannel.invokeMethod<String>('getState');
      return RecordingState.fromName(name!);
    });
  }

  @override
  Stream<RecordingState> get states {
    return _states ??= _events
        .where((event) => event is String)
        .map((event) => RecordingState.fromName(event! as String))
        .handleError(
          (Object e) => throw RecorderException.fromPlatformException(e as PlatformException),
          test: (e) => e is PlatformException,
        );
  }

  @override
  Stream<RecordingResult> get finishedRecordings {
    return _finishedRecordings ??= _events
        .where((event) => event is Map)
        .map((event) => RecordingResult.fromMap(event! as Map<Object?, Object?>))
        // Failures are reported on [states] only.
        .handleError((Object _) {});
  }

  /// Native events: a state name (`String`) on every state change, and a
  /// result map like the one `stopRecording` returns for every finalized
  /// recording.
  Stream<Object?> get _events =>
      _eventStream ??= stateChannel.receiveBroadcastStream().asBroadcastStream();

  Future<T> _guard<T>(Future<T> Function() call) async {
    try {
      return await call();
    } on PlatformException catch (e) {
      throw RecorderException.fromPlatformException(e);
    } on MissingPluginException {
      throw const RecorderException(
        RecorderErrorCode.unsupportedPlatform,
        'Screen recording is not implemented on this platform.',
      );
    }
  }
}
