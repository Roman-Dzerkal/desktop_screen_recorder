import 'package:plugin_platform_interface/plugin_platform_interface.dart';

import 'desktop_screen_recorder_method_channel.dart';
import 'src/enums/recording_state.dart';
import 'src/models/recording_result.dart';

abstract class DesktopScreenRecorderPlatform extends PlatformInterface {
  /// Constructs a DesktopScreenRecorderPlatform.
  DesktopScreenRecorderPlatform() : super(token: _token);

  static final Object _token = Object();

  static DesktopScreenRecorderPlatform _instance = MethodChannelDesktopScreenRecorder();

  /// The default instance of [DesktopScreenRecorderPlatform] to use.
  ///
  /// Defaults to [MethodChannelDesktopScreenRecorder].
  static DesktopScreenRecorderPlatform get instance => _instance;

  /// Platform-specific implementations should set this with their own
  /// platform-specific class that extends [DesktopScreenRecorderPlatform] when
  /// they register themselves.
  static set instance(DesktopScreenRecorderPlatform instance) {
    PlatformInterface.verifyToken(instance, _token);
    _instance = instance;
  }

  Future<String?> getPlatformVersion() {
    throw UnimplementedError('platformVersion() has not been implemented.');
  }

  /// Starts recording the primary monitor into an MP4 file at [outputPath].
  ///
  /// Completes when the session has entered [RecordingState.recording].
  Future<void> startRecording({required String outputPath, required int fps}) {
    throw UnimplementedError('startRecording() has not been implemented.');
  }

  /// Stops the active recording. Completes only after the file is finalized.
  Future<RecordingResult> stopRecording() {
    throw UnimplementedError('stopRecording() has not been implemented.');
  }

  /// Returns the current state without waiting for the next event.
  Future<RecordingState> getState() {
    throw UnimplementedError('getState() has not been implemented.');
  }

  /// Broadcast stream of state changes.
  Stream<RecordingState> get states {
    throw UnimplementedError('states has not been implemented.');
  }
}
