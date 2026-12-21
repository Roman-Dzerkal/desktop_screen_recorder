import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';

import 'desktop_screen_recorder_platform_interface.dart';
import 'src/enums/recording_state.dart';
import 'src/exceptions/recorder_exception.dart';
import 'src/models/monitor.dart';
import 'src/models/recording_options.dart';
import 'src/models/recording_result.dart';

/// An implementation of [DesktopScreenRecorderPlatform] that uses method channels.
class MethodChannelDesktopScreenRecorder extends DesktopScreenRecorderPlatform {
  /// The method channel used to interact with the native platform.
  @visibleForTesting
  final methodChannel = const MethodChannel('desktop_screen_recorder');

  /// The event channel the native side uses to push state changes.
  ///
  /// Events are state names (`String`); failures arrive as stream errors
  /// (`PlatformException`) and are converted to [RecorderException].
  @visibleForTesting
  final stateChannel = const EventChannel('desktop_screen_recorder/states');

  Stream<RecordingState>? _states;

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
  Future<void> startRecording(RecordingOptions options) {
    return _guard(() => methodChannel.invokeMethod<void>('startRecording', {
          'outputPath': options.outputPath,
          'fps': options.fps,
          'monitorId': options.monitorId,
          'showCursor': options.showCursor,
          'showBorder': options.showBorder,
          'quality': options.quality.name,
          'hardwareEncoder': options.hardwareEncoder,
        }));
  }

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
  Future<RecordingState> getState() {
    return _guard(() async {
      final name = await methodChannel.invokeMethod<String>('getState');
      return RecordingState.fromName(name!);
    });
  }

  @override
  Stream<RecordingState> get states {
    return _states ??= stateChannel
        .receiveBroadcastStream()
        .map((event) => RecordingState.fromName(event as String))
        .handleError(
          (Object e) => throw RecorderException.fromPlatformException(e as PlatformException),
          test: (e) => e is PlatformException,
        )
        .asBroadcastStream();
  }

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
