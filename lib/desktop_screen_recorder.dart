import 'desktop_screen_recorder_platform_interface.dart';
import 'src/enums/recording_state.dart';
import 'src/exceptions/recorder_exception.dart';
import 'src/models/desktop_window.dart';
import 'src/models/monitor.dart';
import 'src/models/recording_options.dart';
import 'src/models/recording_result.dart';
import 'src/validation/recording_options_validator.dart';

export 'src/enums/recording_end_reason.dart';
export 'src/enums/recording_state.dart';
export 'src/enums/video_quality.dart';
export 'src/enums/video_resolution.dart';
export 'src/exceptions/recorder_exception.dart';
export 'src/models/capture_source.dart';
export 'src/models/desktop_window.dart';
export 'src/models/monitor.dart';
export 'src/models/recording_options.dart';
export 'src/models/recording_result.dart';

/// Records the screen into an MP4 (H.264) file.
///
/// Only one recording session can be active per process.
class DesktopScreenRecorder {
  static DesktopScreenRecorderPlatform get _platform => DesktopScreenRecorderPlatform.instance;

  /// Monitors that can be recorded, primary first. Pass a [Monitor.id] to
  /// `MonitorSource` or `RegionSource`.
  Future<List<Monitor>> getMonitors() => _platform.getMonitors();

  /// Top-level windows that can be recorded. Pass a [DesktopWindow.id] to
  /// `WindowSource`.
  Future<List<DesktopWindow>> getWindows() => _platform.getWindows();

  /// Starts a recording described by [options].
  ///
  /// Completes once the recording is running. Throws [RecorderException] on
  /// failure, e.g. with [RecorderErrorCode.invalidOutputPath] or
  /// [RecorderErrorCode.invalidFps] for invalid options,
  /// [RecorderErrorCode.monitorNotFound], [RecorderErrorCode.windowNotFound]
  /// or [RecorderErrorCode.invalidRegion] for a source that cannot be
  /// recorded, or [RecorderErrorCode.alreadyRecording] if a recording is
  /// active.
  Future<void> startRecording(RecordingOptions options) async {
    validateRecordingOptions(options);
    await _platform.startRecording(options);
  }

  /// Stops the active recording and returns the finalized file.
  ///
  /// Completes only after the MP4 file is finalized. Throws
  /// [RecorderException] with [RecorderErrorCode.notRecording] if nothing is
  /// being recorded, including when the recording already finished because
  /// its source was closed; that result arrives on [finishedRecordings].
  Future<RecordingResult> stopRecording() => _platform.stopRecording();

  /// Current recorder state.
  Future<RecordingState> getState() => _platform.getState();

  /// Broadcast stream of state changes. Errors are [RecorderException]s.
  Stream<RecordingState> get states => _platform.states;

  /// Broadcast stream of every finalized recording, whether it was stopped
  /// with [stopRecording] or finished because its source was closed (see
  /// [RecordingResult.endReason]).
  Stream<RecordingResult> get finishedRecordings => _platform.finishedRecordings;
}
