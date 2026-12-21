import 'desktop_screen_recorder_platform_interface.dart';
import 'src/enums/recording_state.dart';
import 'src/exceptions/recorder_exception.dart';
import 'src/models/monitor.dart';
import 'src/models/recording_options.dart';
import 'src/models/recording_result.dart';
import 'src/validation/recording_options_validator.dart';

export 'src/enums/recording_state.dart';
export 'src/enums/video_quality.dart';
export 'src/exceptions/recorder_exception.dart';
export 'src/models/monitor.dart';
export 'src/models/recording_options.dart';
export 'src/models/recording_result.dart';

/// Records the screen into an MP4 (H.264) file.
///
/// Only one recording session can be active per process.
class DesktopScreenRecorder {
  static DesktopScreenRecorderPlatform get _platform => DesktopScreenRecorderPlatform.instance;

  /// Monitors that can be recorded. Pass a [Monitor.id] as
  /// [RecordingOptions.monitorId].
  Future<List<Monitor>> getMonitors() => _platform.getMonitors();

  /// Starts a recording described by [options].
  ///
  /// Completes once the recording is running. Throws [RecorderException] on
  /// failure, e.g. with [RecorderErrorCode.invalidOutputPath] or
  /// [RecorderErrorCode.invalidFps] for invalid options,
  /// [RecorderErrorCode.monitorNotFound] for an unknown monitor or
  /// [RecorderErrorCode.alreadyRecording] if a recording is active.
  Future<void> startRecording(RecordingOptions options) async {
    validateRecordingOptions(options);
    await _platform.startRecording(options);
  }

  /// Stops the active recording and returns the finalized file.
  ///
  /// Completes only after the MP4 file is finalized. Throws
  /// [RecorderException] with [RecorderErrorCode.notRecording] if nothing is
  /// being recorded.
  Future<RecordingResult> stopRecording() => _platform.stopRecording();

  /// Current recorder state.
  Future<RecordingState> getState() => _platform.getState();

  /// Broadcast stream of state changes. Errors are [RecorderException]s.
  Stream<RecordingState> get states => _platform.states;
}
